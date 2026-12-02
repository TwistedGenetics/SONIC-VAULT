#include "sv/similarity/IvfFlat.h"
#include "BinaryIo.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace sv::similarity {

static_assert (std::endian::native == std::endian::little, "index files are little-endian; a big-endian host needs byte swapping");

namespace {
constexpr char magic[4] = { 'S', 'V', 'I', 'F' };
constexpr std::size_t digestBytes = 16;
sv::Error err (const char* code, std::string message) { return sv::Error { code, std::move (message) }; }
} // namespace

IvfFlatIndex::IvfFlatIndex (int dimension, IvfFlatParams params) : dim (dimension), p (params), delta (dimension)
{
    if (dim <= 0 || dim > 65536)
        throw std::invalid_argument ("IvfFlatIndex: dimension must be between 1 and 65536");
    if (p.nlist <= 0)
        throw std::invalid_argument ("IvfFlatIndex: nlist must be positive");
}

void IvfFlatIndex::train (const float* sample, std::size_t n)
{
    centroids = sphericalKMeans (sample, n, dim, p.nlist, p.coarseIterations, p.seed);
}

void IvfFlatIndex::setExternalRows (std::shared_ptr<const RowSource> rows)
{
    if (rows && rows->dimension() != dim)
        throw std::invalid_argument ("IvfFlatIndex: row source dimension differs");
    externalRows = std::move (rows);
}

int IvfFlatIndex::nearestList (const float* v) const
{
    int best = 0;
    float bestScore = dot (v, centroids.data(), dim);
    for (int c = 1; c < p.nlist; ++c)
    {
        const float s = dot (v, centroids.data() + (std::size_t) c * dim, dim);
        if (s > bestScore) { bestScore = s; best = c; }
    }
    return best;
}

void IvfFlatIndex::encodeBatch (const float* vectors, const ItemId* ids, std::size_t n)
{
    if (! trained())
        throw std::logic_error ("IvfFlatIndex: train before encodeBatch");
    if (built)
        throw std::logic_error ("IvfFlatIndex: encodeBatch after finishBuild; use add()");
    const std::size_t base = stagedList.size();
    stagedList.resize (base + n);
    stagedHalves.resize ((base + n) * (std::size_t) dim);
    for (std::size_t i = 0; i < n; ++i)
    {
        stagedList[base + i] = nearestList (vectors + i * dim);
        floatToHalf (vectors + i * dim, stagedHalves.data() + (base + i) * (std::size_t) dim, (std::size_t) dim);
        idOfRow.push_back (ids[i]);
        removedRow.push_back (0);
    }
}

void IvfFlatIndex::layout (const std::vector<std::int32_t>& list, const std::vector<std::uint16_t>& halves, const std::vector<std::uint32_t>& rows)
{
    // Entry i: list[i], vector halves[i * dim ...], row rows[i]. Positions are grouped by list, in entry
    // order within a list.
    const std::size_t n = list.size();
    offsets.assign ((std::size_t) p.nlist + 1, 0);
    for (std::size_t i = 0; i < n; ++i)
        ++offsets[(std::size_t) list[i] + 1];
    for (int l = 0; l < p.nlist; ++l)
        offsets[(std::size_t) l + 1] += offsets[(std::size_t) l];
    std::vector<std::size_t> fill (offsets.begin(), offsets.end() - 1);
    std::vector<std::uint16_t> s (n * (std::size_t) dim);
    rowOfPos.assign (n, 0);
    posOfRow.assign (idOfRow.size(), noPosition);
    for (std::size_t i = 0; i < n; ++i)
    {
        const std::size_t pos = fill[(std::size_t) list[i]]++;
        std::memcpy (s.data() + pos * (std::size_t) dim, halves.data() + i * (std::size_t) dim, (std::size_t) dim * sizeof (std::uint16_t));
        rowOfPos[pos] = rows[i];
        posOfRow[rows[i]] = (std::uint32_t) pos;
    }
    store = std::move (s);
    removedIndexed = 0;
}

void IvfFlatIndex::rebuildIdIndex (std::vector<std::pair<ItemId, std::uint32_t>> fresh)
{
    std::sort (fresh.begin(), fresh.end());
    std::vector<ItemId> ids;
    std::vector<std::uint32_t> rows;
    ids.reserve (sortedIds.size() + fresh.size());
    rows.reserve (sortedIds.size() + fresh.size());
    std::size_t i = 0, j = 0;
    while (i < sortedIds.size() || j < fresh.size())
    {
        if (i < sortedIds.size() && removedRow[sortedRows[i]])
        {
            ++i;
            continue;
        }
        const bool takeOld = j >= fresh.size() || (i < sortedIds.size() && sortedIds[i] < fresh[j].first);
        const ItemId id = takeOld ? sortedIds[i] : fresh[j].first;
        const std::uint32_t row = takeOld ? sortedRows[i] : fresh[j].second;
        if (! ids.empty() && ids.back() == id)
            throw std::invalid_argument ("IvfFlatIndex: duplicate item id " + std::to_string (id));
        ids.push_back (id);
        rows.push_back (row);
        (takeOld ? i : j) += 1;
    }
    sortedIds = std::move (ids);
    sortedRows = std::move (rows);
}

std::optional<std::uint32_t> IvfFlatIndex::liveRowOf (ItemId id) const
{
    const auto it = std::lower_bound (sortedIds.begin(), sortedIds.end(), id);
    if (it == sortedIds.end() || *it != id)
        return std::nullopt;
    const auto row = sortedRows[(std::size_t) (it - sortedIds.begin())];
    return removedRow[row] ? std::nullopt : std::optional<std::uint32_t> (row);
}

void IvfFlatIndex::finishBuild()
{
    if (built)
        throw std::logic_error ("IvfFlatIndex: finishBuild called twice");
    std::vector<std::pair<ItemId, std::uint32_t>> fresh;
    fresh.reserve (idOfRow.size());
    for (std::size_t r = 0; r < idOfRow.size(); ++r)
        fresh.emplace_back (idOfRow[r], (std::uint32_t) r);
    rebuildIdIndex (std::move (fresh));
    std::vector<std::uint32_t> rows (stagedList.size());
    for (std::size_t i = 0; i < rows.size(); ++i)
        rows[i] = (std::uint32_t) i;
    layout (stagedList, stagedHalves, rows);
    std::vector<std::int32_t>().swap (stagedList);
    std::vector<std::uint16_t>().swap (stagedHalves);
    built = true;
}

std::size_t IvfFlatIndex::size() const
{
    return (rowOfPos.size() - removedIndexed) + (delta.rows() - removedDeltaCount);
}

void IvfFlatIndex::add (ItemId id, const float* unitVector)
{
    remove (id);
    deltaRowOfId[id] = delta.rows();
    delta.append (id, unitVector);
    removedDelta.push_back (0);
}

bool IvfFlatIndex::remove (ItemId id)
{
    if (const auto it = deltaRowOfId.find (id); it != deltaRowOfId.end())
    {
        removedDelta[it->second] = 1;
        ++removedDeltaCount;
        deltaRowOfId.erase (it);
        return true;
    }
    if (const auto row = liveRowOf (id))
    {
        removedRow[*row] = 1;
        if (posOfRow[*row] != noPosition)
            ++removedIndexed;
        return true;
    }
    return false;
}

void IvfFlatIndex::mergeDelta()
{
    if (! built)
        throw std::logic_error ("IvfFlatIndex: finishBuild before mergeDelta");
    std::vector<std::int32_t> list;
    std::vector<std::uint16_t> halves;
    std::vector<std::uint32_t> rows;
    const std::size_t live = size();
    list.reserve (live);
    halves.reserve (live * (std::size_t) dim);
    rows.reserve (live);
    for (int l = 0; l < p.nlist; ++l)
        for (std::size_t pos = offsets[(std::size_t) l]; pos < offsets[(std::size_t) l + 1]; ++pos)
        {
            if (removedRow[rowOfPos[pos]])
                continue;
            list.push_back (l);
            halves.insert (halves.end(), store.begin() + (std::ptrdiff_t) (pos * (std::size_t) dim),
                           store.begin() + (std::ptrdiff_t) ((pos + 1) * (std::size_t) dim));
            rows.push_back (rowOfPos[pos]);
        }
    // New rows come after the external source's rows (padded as removed if the build used only part of it).
    const std::size_t extRows = externalRows ? externalRows->rows() : 0;
    if (idOfRow.size() < extRows)
    {
        idOfRow.resize (extRows, -1);
        removedRow.resize (extRows, 1);
    }
    std::vector<std::pair<ItemId, std::uint32_t>> fresh;
    std::vector<float> v ((std::size_t) dim);
    for (std::size_t r = 0; r < delta.rows(); ++r)
    {
        if (removedDelta[r])
            continue;
        halfToFloat (delta.row (r), v.data(), (std::size_t) dim);
        const auto row = (std::uint32_t) idOfRow.size();
        idOfRow.push_back (delta.id (r));
        removedRow.push_back (0);
        list.push_back (nearestList (v.data()));
        halves.insert (halves.end(), delta.row (r), delta.row (r) + dim);
        rows.push_back (row);
        fresh.emplace_back (delta.id (r), row);
    }
    rebuildIdIndex (std::move (fresh));
    layout (list, halves, rows);
    delta.clear();
    removedDelta.clear();
    deltaRowOfId = {};
    removedDeltaCount = 0;
}

std::vector<Neighbour> IvfFlatIndex::search (const float* query, const SearchParams& params) const
{
    if (params.k <= 0)
        return {};
    TopK result ((std::size_t) params.k);
    if (built && trained())
    {
        std::vector<std::pair<float, int>> coarse ((std::size_t) p.nlist);
        for (int l = 0; l < p.nlist; ++l)
            coarse[(std::size_t) l] = { dot (query, centroids.data() + (std::size_t) l * dim, dim), l };
        const int nprobe = std::clamp (params.nprobe, 1, p.nlist);
        std::partial_sort (coarse.begin(), coarse.begin() + nprobe, coarse.end(),
                           [] (const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        for (int i = 0; i < nprobe; ++i)
        {
            const int l = coarse[(std::size_t) i].second;
            for (std::size_t pos = offsets[(std::size_t) l]; pos < offsets[(std::size_t) l + 1]; ++pos)
            {
                const std::uint32_t row = rowOfPos[pos];
                if (removedRow[row] || idOfRow[row] == params.exclude)
                    continue;
                result.offer (idOfRow[row], dotHalf (query, store.data() + pos * (std::size_t) dim, dim));
            }
        }
    }
    for (std::size_t r = 0; r < delta.rows(); ++r)
        if (! removedDelta[r] && delta.id (r) != params.exclude)
            result.offer (delta.id (r), dotHalf (query, delta.row (r), dim));
    return result.sorted();
}

std::size_t IvfFlatIndex::memoryBytes() const
{
    const std::size_t deltaMap = deltaRowOfId.bucket_count() * sizeof (void*)
                               + deltaRowOfId.size() * (sizeof (ItemId) + sizeof (std::size_t) + 2 * sizeof (void*));
    return centroids.capacity() * sizeof (float) + offsets.capacity() * sizeof (std::size_t) + store.capacity() * sizeof (std::uint16_t)
         + (rowOfPos.capacity() + posOfRow.capacity() + sortedRows.capacity()) * sizeof (std::uint32_t)
         + (idOfRow.capacity() + sortedIds.capacity()) * sizeof (ItemId) + removedRow.capacity()
         + stagedList.capacity() * sizeof (std::int32_t) + stagedHalves.capacity() * sizeof (std::uint16_t)
         + delta.memoryBytes() + removedDelta.capacity() + deltaMap;
}

IvfPqIndex::Stats IvfFlatIndex::stats() const
{
    IvfPqIndex::Stats s;
    s.indexed = rowOfPos.size() - removedIndexed;
    s.delta = delta.rows() - removedDeltaCount;
    s.removed = removedIndexed + removedDeltaCount;
    if (offsets.size() > 1)
    {
        std::vector<std::size_t> sizes;
        for (std::size_t l = 0; l + 1 < offsets.size(); ++l)
            sizes.push_back (offsets[l + 1] - offsets[l]);
        std::sort (sizes.begin(), sizes.end());
        s.minList = sizes.front();
        s.maxList = sizes.back();
        s.medianList = sizes[sizes.size() / 2];
        s.emptyLists = (std::size_t) std::count (sizes.begin(), sizes.end(), std::size_t { 0 });
    }
    return s;
}

// ---- index files -------------------------------------------------------------------------------------

sv::Result<std::uint64_t> IvfFlatIndex::save (const std::filesystem::path& file) const
{
    if (! trained() || ! built)
        return err ("not_built", "train, encode and finishBuild before saving");
    if (delta.rows() > 0)
        return err ("delta_not_merged", "the index has items in its delta list: call mergeDelta before saving");
    const std::uint64_t extRows = externalRows ? externalRows->rows() : 0;
    std::vector<ItemId> ids = idOfRow;
    std::vector<std::uint8_t> removed = removedRow;
    std::vector<std::uint32_t> pos = posOfRow;
    if (ids.size() < extRows)
    {
        ids.resize ((std::size_t) extRows, -1);
        removed.resize ((std::size_t) extRows, 1);
        pos.resize ((std::size_t) extRows, noPosition);
    }
    const std::uint64_t own = ids.size() - extRows;
    sv::Hash128 extDigest;
    if (externalRows)
        extDigest = rowsDigest (*externalRows);
    io::Writer w;
    w.putBytes (magic, 4);
    w.put (fileVersion);
    w.put ((std::uint32_t) dim);
    w.put ((std::uint32_t) p.nlist);
    w.put ((std::uint32_t) p.coarseIterations);
    w.put ((std::uint64_t) p.seed);
    w.put ((std::uint64_t) rowOfPos.size());
    w.put ((std::uint64_t) ids.size());
    w.put (extRows);
    w.putBytes (extDigest.bytes.data(), digestBytes);
    w.put (own);
    w.putArray (centroids);
    std::vector<std::uint64_t> off (offsets.begin(), offsets.end());
    w.putArray (off);
    w.putArray (rowOfPos);
    w.putArray (ids);
    w.putArray (removed);
    // Vectors of the index's own rows (those not in the external source), by row; zeros for a row with no
    // position (removed and merged away), which is never read.
    const std::vector<std::uint16_t> zeros ((std::size_t) dim, 0);
    for (std::uint64_t r = extRows; r < ids.size(); ++r)
        w.putBytes (pos[(std::size_t) r] == noPosition ? zeros.data() : store.data() + (std::size_t) pos[(std::size_t) r] * (std::size_t) dim,
                    (std::size_t) dim * sizeof (std::uint16_t));
    const auto sum = xxh3_128 (w.buf.data(), w.buf.size());
    w.putBytes (sum.bytes.data(), digestBytes);
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    out.write (w.buf.data(), (std::streamsize) w.buf.size());
    out.flush();
    if (! out)
        return err ("io_error", "cannot write " + file.string());
    return (std::uint64_t) w.buf.size();
}

sv::Result<std::unique_ptr<IvfFlatIndex>> IvfFlatIndex::load (const std::filesystem::path& file, std::shared_ptr<const RowSource> externalRows)
{
    using R = sv::Result<std::unique_ptr<IvfFlatIndex>>;
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return err ("io_error", "cannot open " + file.string());
    const std::string buf ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    if (buf.size() < 4 + digestBytes || std::memcmp (buf.data(), magic, 4) != 0)
        return err ("bad_format", "not an IVF-Flat index file");
    const std::size_t payload = buf.size() - digestBytes;
    io::Reader rd (buf, payload);
    char m4[4];
    std::uint32_t version = 0, dim32 = 0, nlist = 0, coarseIt = 0;
    std::uint64_t seed = 0, positions = 0, rows = 0, extRows = 0, own = 0;
    sv::Hash128 extDigest;
    rd.getBytes (m4, 4);
    if (! rd.get (version) || version != fileVersion)
        return err ("bad_format", "unsupported index file version");
    if (! rd.get (dim32) || ! rd.get (nlist) || ! rd.get (coarseIt) || ! rd.get (seed) || ! rd.get (positions) || ! rd.get (rows)
        || ! rd.get (extRows) || ! rd.getBytes (extDigest.bytes.data(), digestBytes) || ! rd.get (own))
        return err ("bad_format", "truncated header");
    if (dim32 == 0 || dim32 > 65536 || nlist == 0 || nlist > (1u << 24) || rows != extRows + own || positions > rows || rows > 0xfffffffeull)
        return err ("bad_format", "implausible header");
    const std::uint64_t expected = 4 + 4 * 4 + 8 * 4 + digestBytes + 8 + (std::uint64_t) nlist * dim32 * 4 + ((std::uint64_t) nlist + 1) * 8
                                 + positions * 4 + rows * 8 + rows + own * dim32 * 2;
    if (expected != payload)
        return err ("bad_format", "file size does not match its header (truncated or damaged)");
    const auto sum = xxh3_128 (buf.data(), payload);
    if (std::memcmp (sum.bytes.data(), buf.data() + payload, digestBytes) != 0)
        return err ("checksum_mismatch", "index file checksum mismatch");
    if (extRows > 0 && ! externalRows)
        return err ("missing_row_source", "this index's vectors are in an external vector file; none was given");
    if (extRows == 0 && externalRows)
        return err ("unexpected_row_source", "this index holds its own vectors; an external vector file was given");
    if (externalRows)
    {
        if (externalRows->dimension() != (int) dim32 || externalRows->rows() != extRows)
            return err ("different_vectors", "the vector file's dimension or row count differs from the one the index was built from");
        if (! (rowsDigest (*externalRows) == extDigest))
            return err ("different_vectors", "the vector file's contents differ from the ones the index was built from");
    }
    auto ix = std::make_unique<IvfFlatIndex> ((int) dim32, IvfFlatParams { (int) nlist, (int) coarseIt, seed });
    std::vector<std::uint64_t> off;
    std::vector<std::uint16_t> ownHalves;
    if (! rd.getArray (ix->centroids, (std::uint64_t) nlist * dim32) || ! rd.getArray (off, (std::uint64_t) nlist + 1)
        || ! rd.getArray (ix->rowOfPos, positions) || ! rd.getArray (ix->idOfRow, rows) || ! rd.getArray (ix->removedRow, rows)
        || ! rd.getArray (ownHalves, own * dim32) || ! rd.atEnd())
        return err ("bad_format", "truncated arrays");
    if (off.front() != 0 || off.back() != positions || ! std::is_sorted (off.begin(), off.end()))
        return err ("bad_format", "list offsets are not consistent");
    for (auto f : ix->removedRow)
        if (f > 1) return err ("bad_format", "a tombstone flag is not 0 or 1");
    ix->posOfRow.assign ((std::size_t) rows, noPosition);
    for (std::size_t pos = 0; pos < ix->rowOfPos.size(); ++pos)
    {
        const auto r = ix->rowOfPos[pos];
        if (r >= rows || ix->posOfRow[r] != noPosition)
            return err ("bad_format", "a position names a missing row, or a row has two positions");
        ix->posOfRow[r] = (std::uint32_t) pos;
    }
    ix->offsets.assign (off.begin(), off.end());
    // The list-ordered vectors: own rows from the file, external rows from the (verified) source.
    ix->store.assign ((std::size_t) positions * dim32, 0);
    for (std::uint64_t r = extRows; r < rows; ++r)
        if (const auto pos = ix->posOfRow[(std::size_t) r]; pos != noPosition)
            std::memcpy (ix->store.data() + (std::size_t) pos * dim32, ownHalves.data() + (r - extRows) * dim32, (std::size_t) dim32 * 2);
    if (externalRows)
    {
        const std::size_t chunk = 4096;
        std::vector<std::uint16_t> tmp (chunk * dim32);
        for (std::uint64_t first = 0; first < extRows; first += chunk)
        {
            const std::size_t c = (std::size_t) std::min<std::uint64_t> (chunk, extRows - first);
            externalRows->readRows ((std::size_t) first, c, tmp.data());
            for (std::size_t i = 0; i < c; ++i)
                if (const auto pos = ix->posOfRow[(std::size_t) first + i]; pos != noPosition)
                    std::memcpy (ix->store.data() + (std::size_t) pos * dim32, tmp.data() + i * dim32, (std::size_t) dim32 * 2);
        }
    }
    ix->externalRows = std::move (externalRows);
    std::vector<std::pair<ItemId, std::uint32_t>> live;
    for (std::size_t r = 0; r < ix->idOfRow.size(); ++r)
        if (! ix->removedRow[r])
            live.emplace_back (ix->idOfRow[r], (std::uint32_t) r);
    try
    {
        ix->rebuildIdIndex (std::move (live));
    }
    catch (const std::invalid_argument& e)
    {
        return err ("bad_format", e.what());
    }
    std::size_t removedPositions = 0;
    for (auto r : ix->rowOfPos)
        removedPositions += ix->removedRow[r];
    ix->removedIndexed = removedPositions;
    ix->built = true;
    return R (std::move (ix));
}

} // namespace sv::similarity
