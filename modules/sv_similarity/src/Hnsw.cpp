#include "sv/similarity/Hnsw.h"
#include "BinaryIo.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <queue>
#include <stdexcept>

namespace sv::similarity {

static_assert (std::endian::native == std::endian::little, "index files are little-endian; a big-endian host needs byte swapping");

namespace {
constexpr char magic[4] = { 'S', 'V', 'H', 'N' };
constexpr std::size_t digestBytes = 16;
sv::Error err (const char* code, std::string message) { return sv::Error { code, std::move (message) }; }

/** Per-thread visited marks: a stamp per node, so a search clears nothing. */
struct Visited
{
    std::vector<std::uint32_t> mark;
    std::uint32_t stamp = 0;
    void begin (std::size_t n)
    {
        if (mark.size() < n)
            mark.resize (n, 0);
        if (++stamp == 0)
        {
            std::fill (mark.begin(), mark.end(), 0);
            stamp = 1;
        }
    }
    bool test_and_set (std::uint32_t node)
    {
        if (mark[node] == stamp)
            return true;
        mark[node] = stamp;
        return false;
    }
};
thread_local Visited visited;
} // namespace

HnswIndex::HnswIndex (int dimension, HnswParams params)
    : dim (dimension), p (params), levelMult (0.0), rng (params.seed), store (dimension)
{
    if (dim <= 0 || dim > 65536)
        throw std::invalid_argument ("HnswIndex: dimension must be between 1 and 65536");
    if (p.M < 2 || p.efConstruction < 1)
        throw std::invalid_argument ("HnswIndex: M must be at least 2 and efConstruction positive");
    levelMult = 1.0 / std::log ((double) p.M);
}

void HnswIndex::setExternalRows (std::shared_ptr<const MappedVectorFile> rows)
{
    if (count() != 0)
        throw std::invalid_argument ("HnswIndex: external rows are set on an empty index only");
    if (! rows || ! rows->ok() || rows->dimension() != dim)
        throw std::invalid_argument ("HnswIndex: external rows missing or of another dimension");
    ext = std::move (rows);
    store = VectorStore (dim);                         // no in-memory rows (frees any reserved capacity)
}

void HnswIndex::reserve (std::size_t n)
{
    if (ext)
        extIds.reserve (n);
    else
        store.reserve (n);
    level.reserve (n);
    links0.reserve (n);
    upper.reserve (n);
    removed.reserve (n);
    nodeOf.reserve (n);
}

std::vector<HnswIndex::Candidate> HnswIndex::searchLayer (const float* q, std::uint32_t start, int ef, int lv) const
{
    // Best-first search: `todo` pops the best candidate, `best` keeps the ef best found (worst on top).
    auto better = [] (const Candidate& a, const Candidate& b) { return a.score > b.score || (a.score == b.score && a.node < b.node); };
    auto worseFirst = [&] (const Candidate& a, const Candidate& b) { return better (a, b); };       // priority_queue: top = worst
    auto bestFirst = [&] (const Candidate& a, const Candidate& b) { return better (b, a); };        // priority_queue: top = best
    std::priority_queue<Candidate, std::vector<Candidate>, decltype (bestFirst)> todo (bestFirst);
    std::priority_queue<Candidate, std::vector<Candidate>, decltype (worseFirst)> best (worseFirst);
    visited.begin (count());
    visited.test_and_set (start);
    const Candidate s { scoreTo (q, start), start };
    todo.push (s);
    best.push (s);
    while (! todo.empty())
    {
        const Candidate c = todo.top();
        if ((int) best.size() >= ef && better (best.top(), c))
            break;
        todo.pop();
        for (std::uint32_t nb : links (c.node, lv))
        {
            if (visited.test_and_set (nb))
                continue;
            const Candidate x { scoreTo (q, nb), nb };
            if ((int) best.size() < ef || better (x, best.top()))
            {
                todo.push (x);
                best.push (x);
                if ((int) best.size() > ef)
                    best.pop();
            }
        }
    }
    std::vector<Candidate> out;
    out.reserve (best.size());
    while (! best.empty())
    {
        out.push_back (best.top());
        best.pop();
    }
    std::reverse (out.begin(), out.end());           // best first
    return out;
}

// Build-time scratch, per thread (add() is the only writer; search() never uses it).
namespace {
struct BuildScratch
{
    std::vector<float> kept;       // float rows of the neighbours kept so far, one after another
    std::vector<float> cand;       // float rows of shrink()'s candidates
    std::vector<float> one;        // one candidate row
    std::vector<std::uint32_t> keep;
};
thread_local BuildScratch scratch;
} // namespace

std::vector<std::uint32_t> HnswIndex::selectNeighbours (const std::vector<Candidate>& candidates, int m, const float* rows) const
{
    // Heuristic (Algorithm 4): keep a candidate only if it is closer to the base than to every neighbour
    // already kept. Candidates come best first; scores are similarities to the base.
    // Each candidate's row is converted to float once (or given in `rows`, one per candidate), and the
    // rows of the kept neighbours are kept converted, so the pairwise comparisons are float-float dots.
    // dot (a, h2f (row)) gives the same bits as dotHalf (a, row): the same products in the same lane order
    // (VectorStore.h), so the graph is the one the earlier version built.
    const auto D = (std::size_t) dim;
    auto& keep = scratch.keep;
    keep.clear();
    auto& kept = scratch.kept;
    if (kept.size() < (std::size_t) m * D)
        kept.resize ((std::size_t) m * D);
    if (scratch.one.size() < D)
        scratch.one.resize (D);
    for (std::size_t ci = 0; ci < candidates.size(); ++ci)
    {
        if ((int) keep.size() >= m)
            break;
        const auto& c = candidates[ci];
        const float* cv = rows ? rows + ci * D : scratch.one.data();
        if (! rows)
            halfToFloat (rowOf (c.node), scratch.one.data(), D);
        bool good = true;
        for (std::size_t k = 0; k < keep.size(); ++k)
            if (dot (cv, kept.data() + k * D, dim) > c.score)
            {
                good = false;
                break;
            }
        if (good)
        {
            std::copy (cv, cv + D, kept.data() + keep.size() * D);
            keep.push_back (c.node);
        }
    }
    if (p.keepPrunedConnections && (int) keep.size() < m)
    {
        // keepPrunedConnections: the pruned candidates, best first, fill the remaining slots.
        for (const auto& c : candidates)
        {
            if ((int) keep.size() >= m)
                break;
            if (std::find (keep.begin(), keep.end(), c.node) == keep.end())
                keep.push_back (c.node);
        }
    }
    return keep;
}

void HnswIndex::shrink (std::uint32_t node, int lv, int maxLinks)
{
    auto& l = links (node, lv);
    const auto D = (std::size_t) dim;
    std::vector<float> base (D);
    halfToFloat (rowOf (node), base.data(), D);
    auto& cand = scratch.cand;
    if (cand.size() < l.size() * D)
        cand.resize (l.size() * D);
    std::vector<Candidate> c;
    c.reserve (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        halfToFloat (rowOf (l[i]), cand.data() + i * D, D);
        c.push_back ({ dot (base.data(), cand.data() + i * D, dim), l[i] });   // = dotHalf (base, row), bit for bit
    }
    // Sort an index permutation, then the rows with it, so each candidate keeps its converted row.
    std::vector<std::uint32_t> order (c.size());
    for (std::uint32_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::sort (order.begin(), order.end(), [&] (std::uint32_t a, std::uint32_t b)
               { return c[a].score > c[b].score || (c[a].score == c[b].score && c[a].node < c[b].node); });
    std::vector<Candidate> sorted;
    sorted.reserve (c.size());
    std::vector<float> rows (c.size() * D);
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        sorted.push_back (c[order[i]]);
        std::copy (cand.data() + order[i] * D, cand.data() + (order[i] + 1) * D, rows.data() + i * D);
    }
    l = selectNeighbours (sorted, maxLinks, rows.data());
}

void HnswIndex::add (ItemId id, const float* v)
{
    if (nodeOf.count (id))
        throw std::invalid_argument ("HnswIndex: duplicate item id " + std::to_string (id));
    const auto node = (std::uint32_t) count();
    if (ext)
    {
        if (node >= ext->rows())
            throw std::invalid_argument ("HnswIndex: the external rows end before node " + std::to_string (node));
        thread_local std::vector<std::uint16_t> h;
        h.resize ((std::size_t) dim);
        floatToHalf (v, h.data(), (std::size_t) dim);
        if (std::memcmp (h.data(), ext->row (node), (std::size_t) dim * sizeof (std::uint16_t)) != 0)
            throw std::invalid_argument ("HnswIndex: item " + std::to_string (id) + " is not row " + std::to_string (node) + " of the external rows");
        extIds.push_back (id);
    }
    else
        store.append (id, v);
    const double u = ((double) (rng.next() >> 11) + 1.0) * 0x1p-53;       // (0, 1]
    const int lvl = (int) std::floor (-std::log (u) * levelMult);
    level.push_back (lvl);
    links0.emplace_back();
    links0.back().reserve ((std::size_t) (2 * p.M + 1));   // a full list plus the link that triggers a shrink
    upper.emplace_back ((std::size_t) lvl);
    removed.push_back (0);
    nodeOf.emplace (id, node);
    if (topLevel < 0)
    {
        entry = node;
        topLevel = lvl;
        return;
    }
    std::uint32_t ep = entry;
    float epScore = scoreTo (v, ep);
    for (int lc = topLevel; lc > lvl; --lc)
    {
        for (bool changed = true; changed;)
        {
            changed = false;
            for (std::uint32_t nb : links (ep, lc))
            {
                const float s = scoreTo (v, nb);
                if (s > epScore)
                {
                    ep = nb;
                    epScore = s;
                    changed = true;
                }
            }
        }
    }
    for (int lc = std::min (lvl, topLevel); lc >= 0; --lc)
    {
        const auto W = searchLayer (v, ep, p.efConstruction, lc);
        const auto chosen = selectNeighbours (W, p.M);
        links (node, lc) = chosen;
        const int maxLinks = lc == 0 ? 2 * p.M : p.M;
        for (std::uint32_t e : chosen)
        {
            auto& l = links (e, lc);
            l.push_back (node);
            if ((int) l.size() > maxLinks)
                shrink (e, lc, maxLinks);
        }
        ep = W.front().node;
    }
    if (lvl > topLevel)
    {
        topLevel = lvl;
        entry = node;
    }
}

bool HnswIndex::remove (ItemId id)
{
    const auto it = nodeOf.find (id);
    if (it == nodeOf.end() || removed[it->second])
        return false;
    removed[it->second] = 1;
    ++removedCount;
    return true;
}

std::vector<Neighbour> HnswIndex::search (const float* query, const SearchParams& params) const
{
    if (topLevel < 0 || params.k <= 0)
        return {};
    std::uint32_t ep = entry;
    float epScore = scoreTo (query, ep);
    for (int lc = topLevel; lc > 0; --lc)
        for (bool changed = true; changed;)
        {
            changed = false;
            for (std::uint32_t nb : links (ep, lc))
            {
                const float s = scoreTo (query, nb);
                if (s > epScore)
                {
                    ep = nb;
                    epScore = s;
                    changed = true;
                }
            }
        }
    // Removed items and the excluded one still guide the search but are never returned; widen the search
    // until k live results are found or every node has been considered.
    int ef = std::max (params.ef, params.k + 1);
    for (;;)
    {
        const auto W = searchLayer (query, ep, ef, 0);
        TopK top ((std::size_t) params.k);
        for (const auto& c : W)
        {
            const ItemId id = idOf (c.node);
            if (removed[c.node] || id == params.exclude)
                continue;
            top.offer (id, c.score);
        }
        auto r = top.sorted();
        if ((int) r.size() >= params.k || (std::size_t) ef >= count())
            return r;
        ef = (int) std::min<std::size_t> ((std::size_t) ef * 2, count());
    }
}

std::size_t HnswIndex::level0Links() const
{
    std::size_t s = 0;
    for (const auto& l : links0)
        s += l.size();
    return s;
}

HnswIndex::GraphStats HnswIndex::graphStats() const
{
    GraphStats g;
    g.nodes = links0.size();
    if (topLevel < 0)
        return g;
    std::vector<std::uint8_t> in (g.nodes, 0), seen (g.nodes, 0);
    for (const auto& l : links0)
        for (std::uint32_t nb : l)
            in[nb] = 1;
    for (std::size_t i = 0; i < g.nodes; ++i)
        g.withoutInLinks += in[i] ? 0 : 1;
    std::vector<std::uint32_t> todo { entry };       // a traversal of the directed level-0 links
    seen[entry] = 1;
    while (! todo.empty())
    {
        const std::uint32_t n = todo.back();
        todo.pop_back();
        ++g.reachableFromEntry;
        for (std::uint32_t nb : links0[n])
            if (! seen[nb])
            {
                seen[nb] = 1;
                todo.push_back (nb);
            }
    }
    return g;
}

std::size_t HnswIndex::memoryBytes() const
{
    std::size_t b = store.memoryBytes() + extIds.capacity() * sizeof (ItemId) + level.capacity() * sizeof (int) + removed.capacity();
    b += links0.capacity() * sizeof (std::vector<std::uint32_t>) + upper.capacity() * sizeof (upper[0]);
    for (const auto& l : links0)
        b += l.capacity() * sizeof (std::uint32_t);
    for (const auto& u : upper)
    {
        b += u.capacity() * sizeof (std::vector<std::uint32_t>);
        for (const auto& l : u)
            b += l.capacity() * sizeof (std::uint32_t);
    }
    b += nodeOf.bucket_count() * sizeof (void*) + nodeOf.size() * (sizeof (std::pair<const ItemId, std::uint32_t>) + 2 * sizeof (void*));
    return b;
}

sv::Result<std::uint64_t> HnswIndex::save (const std::filesystem::path& file) const
{
    if (p.keepPrunedConnections)
        return err ("unsupported", "SVHN version 1 cannot record keepPrunedConnections (ann-index/hnsw-f16-0.2-proto, a study option)");
    io::Writer w;
    w.putBytes (magic, 4);
    w.put (fileVersion);
    w.put ((std::uint32_t) dim);
    w.put ((std::uint32_t) p.M);
    w.put ((std::uint32_t) p.efConstruction);
    w.put ((std::uint64_t) p.seed);
    w.put ((std::uint64_t) rng.state);
    w.put ((std::uint64_t) count());
    w.put ((std::int32_t) topLevel);
    w.put ((std::uint32_t) entry);
    w.putArray (ext ? extIds : store.ids());
    w.putArray (removed);
    std::vector<std::int32_t> lv (level.begin(), level.end());
    w.putArray (lv);
    for (std::size_t n = 0; n < level.size(); ++n)
        for (int l = 0; l <= level[n]; ++l)
        {
            const auto& x = links ((std::uint32_t) n, l);
            w.put ((std::uint32_t) x.size());
            w.putArray (x);
        }
    for (std::size_t r = 0; r < count(); ++r)
        w.putBytes (rowOf ((std::uint32_t) r), (std::size_t) dim * sizeof (std::uint16_t));
    const auto sum = xxh3_128 (w.buf.data(), w.buf.size());
    w.putBytes (sum.bytes.data(), digestBytes);
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    out.write (w.buf.data(), (std::streamsize) w.buf.size());
    out.flush();
    if (! out)
        return err ("io_error", "cannot write " + file.string());
    return (std::uint64_t) w.buf.size();
}

sv::Result<std::unique_ptr<HnswIndex>> HnswIndex::load (const std::filesystem::path& file)
{
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return err ("io_error", "cannot open " + file.string());
    const std::string buf ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    if (buf.size() < 4 + digestBytes || std::memcmp (buf.data(), magic, 4) != 0)
        return err ("bad_format", "not an HNSW index file");
    const std::size_t payload = buf.size() - digestBytes;
    const auto sum = xxh3_128 (buf.data(), payload);
    if (std::memcmp (sum.bytes.data(), buf.data() + payload, digestBytes) != 0)
        return err ("checksum_mismatch", "index file checksum mismatch");
    io::Reader rd (buf, payload);
    char m4[4];
    std::uint32_t version = 0, dim32 = 0, M = 0, efc = 0, ent = 0;
    std::uint64_t seed = 0, state = 0, n = 0;
    std::int32_t top = -1;
    rd.getBytes (m4, 4);
    if (! rd.get (version) || version != fileVersion)
        return err ("bad_format", "unsupported index file version");
    if (! rd.get (dim32) || ! rd.get (M) || ! rd.get (efc) || ! rd.get (seed) || ! rd.get (state) || ! rd.get (n) || ! rd.get (top) || ! rd.get (ent))
        return err ("bad_format", "truncated header");
    if (dim32 == 0 || dim32 > 65536 || M < 2 || M > 1024 || efc == 0 || n > 0xfffffffeull || (n > 0 && (top < 0 || ent >= n)) || (n == 0 && top != -1))
        return err ("bad_format", "implausible header");
    auto ix = std::make_unique<HnswIndex> ((int) dim32, HnswParams { (int) M, (int) efc, seed });
    ix->rng.state = state;
    std::vector<ItemId> ids;
    std::vector<std::int32_t> lv;
    if (! rd.getArray (ids, n) || ! rd.getArray (ix->removed, n) || ! rd.getArray (lv, n))
        return err ("bad_format", "truncated arrays");
    ix->level.assign (lv.begin(), lv.end());
    ix->links0.resize ((std::size_t) n);
    ix->upper.resize ((std::size_t) n);
    for (std::size_t i = 0; i < n; ++i)
    {
        if (lv[i] < 0 || lv[i] > top)
            return err ("bad_format", "implausible node level");
        ix->upper[i].resize ((std::size_t) lv[i]);
        for (int l = 0; l <= lv[i]; ++l)
        {
            std::uint32_t c = 0;
            if (! rd.get (c) || c > (std::uint32_t) (2 * M) || ! rd.getArray (ix->links ((std::uint32_t) i, l), c))
                return err ("bad_format", "truncated links");
            for (std::uint32_t x : ix->links ((std::uint32_t) i, l))
                if (x >= n || lv[x] < l)
                    return err ("bad_format", "a link points outside the graph");
        }
    }
    std::vector<std::uint16_t> row (dim32);
    ix->store.reserve ((std::size_t) n);
    for (std::size_t i = 0; i < n; ++i)
    {
        if (! rd.getBytes (row.data(), (std::size_t) dim32 * sizeof (std::uint16_t)))
            return err ("bad_format", "truncated rows");
        ix->store.appendHalf (ids[i], row.data());
        if (! ix->nodeOf.emplace (ids[i], (std::uint32_t) i).second)
            return err ("bad_format", "duplicate item id");
        ix->removedCount += ix->removed[i] ? 1 : 0;
    }
    if (! rd.atEnd())
        return err ("bad_format", "trailing bytes");
    ix->topLevel = top;
    ix->entry = ent;
    return ix;
}

} // namespace sv::similarity
