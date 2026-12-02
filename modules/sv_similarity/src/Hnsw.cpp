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

void HnswIndex::reserve (std::size_t n)
{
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
    visited.begin (store.rows());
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

std::vector<std::uint32_t> HnswIndex::selectNeighbours (const std::vector<Candidate>& candidates, int m) const
{
    // Heuristic (Algorithm 4): keep a candidate only if it is closer to the base than to every neighbour
    // already kept. Candidates come best first; scores are similarities to the base.
    std::vector<std::uint32_t> keep;
    std::vector<float> cv ((std::size_t) dim);
    for (const auto& c : candidates)
    {
        if ((int) keep.size() >= m)
            break;
        halfToFloat (store.row (c.node), cv.data(), (std::size_t) dim);
        bool good = true;
        for (std::uint32_t r : keep)
            if (dotHalf (cv.data(), store.row (r), dim) > c.score)
            {
                good = false;
                break;
            }
        if (good)
            keep.push_back (c.node);
    }
    return keep;
}

void HnswIndex::shrink (std::uint32_t node, int lv, int maxLinks)
{
    auto& l = links (node, lv);
    std::vector<float> base ((std::size_t) dim);
    halfToFloat (store.row (node), base.data(), (std::size_t) dim);
    std::vector<Candidate> c;
    c.reserve (l.size());
    for (std::uint32_t nb : l)
        c.push_back ({ dotHalf (base.data(), store.row (nb), dim), nb });
    std::sort (c.begin(), c.end(), [] (const Candidate& a, const Candidate& b) { return a.score > b.score || (a.score == b.score && a.node < b.node); });
    l = selectNeighbours (c, maxLinks);
}

void HnswIndex::add (ItemId id, const float* v)
{
    if (nodeOf.count (id))
        throw std::invalid_argument ("HnswIndex: duplicate item id " + std::to_string (id));
    const auto node = (std::uint32_t) store.rows();
    store.append (id, v);
    const double u = ((double) (rng.next() >> 11) + 1.0) * 0x1p-53;       // (0, 1]
    const int lvl = (int) std::floor (-std::log (u) * levelMult);
    level.push_back (lvl);
    links0.emplace_back();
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
            const ItemId id = store.id (c.node);
            if (removed[c.node] || id == params.exclude)
                continue;
            top.offer (id, c.score);
        }
        auto r = top.sorted();
        if ((int) r.size() >= params.k || (std::size_t) ef >= store.rows())
            return r;
        ef = (int) std::min<std::size_t> ((std::size_t) ef * 2, store.rows());
    }
}

std::size_t HnswIndex::level0Links() const
{
    std::size_t s = 0;
    for (const auto& l : links0)
        s += l.size();
    return s;
}

std::size_t HnswIndex::memoryBytes() const
{
    std::size_t b = store.memoryBytes() + level.capacity() * sizeof (int) + removed.capacity();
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
    io::Writer w;
    w.putBytes (magic, 4);
    w.put (fileVersion);
    w.put ((std::uint32_t) dim);
    w.put ((std::uint32_t) p.M);
    w.put ((std::uint32_t) p.efConstruction);
    w.put ((std::uint64_t) p.seed);
    w.put ((std::uint64_t) rng.state);
    w.put ((std::uint64_t) store.rows());
    w.put ((std::int32_t) topLevel);
    w.put ((std::uint32_t) entry);
    w.putArray (store.ids());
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
    for (std::size_t r = 0; r < store.rows(); ++r)
        w.putBytes (store.row (r), (std::size_t) dim * sizeof (std::uint16_t));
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
