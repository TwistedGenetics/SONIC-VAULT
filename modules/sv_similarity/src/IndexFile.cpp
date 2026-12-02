// IVF-PQ index files (Stream E, ADR draft E2): save and load with a version, a checksum and the digest
// of the external vectors the index was built from.
#include "sv/similarity/VectorIndex.h"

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

constexpr char magic[4] = { 'S', 'V', 'I', 'P' };
constexpr std::size_t digestBytes = 16;

sv::Error err (const char* code, std::string message) { return sv::Error { code, std::move (message) }; }

class Writer
{
public:
    template <typename T>
    void put (const T& v) { buf.append (reinterpret_cast<const char*> (&v), sizeof (T)); }
    template <typename T>
    void putArray (const std::vector<T>& v) { buf.append (reinterpret_cast<const char*> (v.data()), v.size() * sizeof (T)); }
    void putBytes (const void* p, std::size_t n) { buf.append (static_cast<const char*> (p), n); }
    std::string buf;
};

class Reader
{
public:
    Reader (const std::string& b, std::size_t end) : buf (b), limit (end) {}
    template <typename T>
    bool get (T& v)
    {
        if (limit - at < sizeof (T)) return false;
        std::memcpy (&v, buf.data() + at, sizeof (T));
        at += sizeof (T);
        return true;
    }
    template <typename T>
    bool getArray (std::vector<T>& v, std::uint64_t n)
    {
        if (n > (limit - at) / sizeof (T)) return false;
        v.resize ((std::size_t) n);
        std::memcpy (v.data(), buf.data() + at, (std::size_t) n * sizeof (T));
        at += (std::size_t) n * sizeof (T);
        return true;
    }
    bool getBytes (void* p, std::size_t n)
    {
        if (limit - at < n) return false;
        std::memcpy (p, buf.data() + at, n);
        at += n;
        return true;
    }
    bool atEnd() const { return at == limit; }
private:
    const std::string& buf;
    std::size_t limit, at = 0;
};

} // namespace

sv::Hash128 rowsDigest (const RowSource& rows)
{
    Xxh3Stream h;
    const std::string header = "sv-ivfpq-rows/1:" + std::to_string (rows.dimension()) + ":" + std::to_string (rows.rows());
    h.update (header.data(), header.size());
    const std::size_t chunk = 4096;
    std::vector<std::uint16_t> buf (chunk * (std::size_t) std::max (1, rows.dimension()));
    for (std::size_t first = 0; first < rows.rows(); first += chunk)
    {
        const std::size_t c = std::min (chunk, rows.rows() - first);
        rows.readRows (first, c, buf.data());
        h.update (buf.data(), c * (std::size_t) rows.dimension() * sizeof (std::uint16_t));
    }
    return h.digest();
}

sv::Result<std::uint64_t> IvfPqIndex::save (const std::filesystem::path& file) const
{
    if (! trained() || offsets.empty() || ! stagedList.empty())
        return err ("not_built", "train, encode and finishBuild before saving");
    if (delta.rows() > 0)
        return err ("delta_not_merged", "the index has items in its delta list: call mergeDelta before saving");
    const std::uint64_t extRows = externalRows ? externalRows->rows() : 0;
    // Rows of the external source that were never encoded (an index built on part of the file) are
    // written as removed rows with id -1, so the row arrays always cover the whole source.
    std::vector<ItemId> ids = idOfRow;
    std::vector<std::uint8_t> removed = removedRow;
    if (ids.size() < extRows)
    {
        ids.resize ((std::size_t) extRows, -1);
        removed.resize ((std::size_t) extRows, 1);
    }
    if (ids.size() != extRows + ownRows.rows())
        return err ("not_built", "rows held by the index do not match its row sources");
    sv::Hash128 extDigest;
    if (externalRows)
        extDigest = rowsDigest (*externalRows);
    Writer w;
    w.putBytes (magic, 4);
    w.put (fileVersion);
    w.put ((std::uint32_t) dim);
    w.put ((std::uint32_t) p.nlist);
    w.put ((std::uint32_t) p.m);
    w.put ((std::uint32_t) p.coarseIterations);
    w.put ((std::uint32_t) p.pqIterations);
    w.put ((std::uint64_t) p.seed);
    w.put ((std::uint64_t) rowOfPos.size());                // positions
    w.put ((std::uint64_t) ids.size());                     // rows
    w.put (extRows);
    w.putBytes (extDigest.bytes.data(), digestBytes);
    w.put ((std::uint64_t) ownRows.rows());
    w.putArray (centroids);
    w.putArray (codebooks);
    std::vector<std::uint64_t> off (offsets.begin(), offsets.end());
    w.putArray (off);
    w.putArray (codes);
    w.putArray (rowOfPos);
    w.putArray (ids);
    w.putArray (removed);
    for (std::size_t r = 0; r < ownRows.rows(); ++r)
        w.putBytes (ownRows.row (r), (std::size_t) dim * sizeof (std::uint16_t));
    const auto sum = xxh3_128 (w.buf.data(), w.buf.size());
    w.putBytes (sum.bytes.data(), digestBytes);
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    out.write (w.buf.data(), (std::streamsize) w.buf.size());
    out.flush();
    if (! out)
        return err ("io_error", "cannot write " + file.string());
    return (std::uint64_t) w.buf.size();
}

sv::Result<std::unique_ptr<IvfPqIndex>> IvfPqIndex::load (const std::filesystem::path& file, std::shared_ptr<const RowSource> externalRows)
{
    using R = sv::Result<std::unique_ptr<IvfPqIndex>>;
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return err ("io_error", "cannot open " + file.string());
    const std::string buf ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    if (buf.size() < 4 + digestBytes || std::memcmp (buf.data(), magic, 4) != 0)
        return err ("bad_format", "not an IVF-PQ index file");
    const std::size_t payload = buf.size() - digestBytes;
    Reader rd (buf, payload);
    char m4[4];
    std::uint32_t version = 0, dim32 = 0, nlist = 0, m = 0, coarseIt = 0, pqIt = 0;
    std::uint64_t seed = 0, positions = 0, rows = 0, extRows = 0, own = 0;
    sv::Hash128 extDigest;
    rd.getBytes (m4, 4);
    if (! rd.get (version) || version != fileVersion)
        return err ("bad_format", "unsupported index file version");
    if (! rd.get (dim32) || ! rd.get (nlist) || ! rd.get (m) || ! rd.get (coarseIt) || ! rd.get (pqIt) || ! rd.get (seed)
        || ! rd.get (positions) || ! rd.get (rows) || ! rd.get (extRows) || ! rd.getBytes (extDigest.bytes.data(), digestBytes) || ! rd.get (own))
        return err ("bad_format", "truncated header");
    if (dim32 == 0 || dim32 > 65536 || m == 0 || dim32 % m != 0 || dim32 / m > 64 || nlist == 0 || nlist > (1u << 24)
        || rows != extRows + own || positions > rows)
        return err ("bad_format", "implausible header");
    // The exact size follows from the header; check it before allocating anything.
    const std::uint64_t dsub = dim32 / m;
    const std::uint64_t expected = 4 + 4 * 6 + 8 + 8 * 3 + digestBytes + 8 + (std::uint64_t) nlist * dim32 * 4 + (std::uint64_t) m * 256 * dsub * 4
                                 + ((std::uint64_t) nlist + 1) * 8 + positions * m + positions * 4 + rows * 8 + rows + own * dim32 * 2;
    if (expected != payload)
        return err ("bad_format", "file size does not match its header (truncated or damaged)");
    const auto sum = xxh3_128 (buf.data(), payload);
    if (std::memcmp (sum.bytes.data(), buf.data() + payload, digestBytes) != 0)
        return err ("checksum_mismatch", "index file checksum mismatch");
    // The vectors it was built from.
    if (extRows > 0 && ! externalRows)
        return err ("missing_row_source", "this index re-ranks from an external vector file; none was given");
    if (extRows == 0 && externalRows)
        return err ("unexpected_row_source", "this index holds its own vectors; an external vector file was given");
    if (externalRows)
    {
        if (externalRows->dimension() != (int) dim32 || externalRows->rows() != extRows)
            return err ("different_vectors", "the vector file's dimension or row count differs from the one the index was built from");
        if (! (rowsDigest (*externalRows) == extDigest))
            return err ("different_vectors", "the vector file's contents differ from the ones the index was built from");
    }
    auto ix = std::make_unique<IvfPqIndex> ((int) dim32, IvfPqParams { (int) nlist, (int) m, (int) coarseIt, (int) pqIt, seed });
    std::vector<std::uint64_t> off;
    std::vector<std::uint16_t> ownHalves;
    if (! rd.getArray (ix->centroids, (std::uint64_t) nlist * dim32) || ! rd.getArray (ix->codebooks, (std::uint64_t) m * 256 * dsub)
        || ! rd.getArray (off, (std::uint64_t) nlist + 1) || ! rd.getArray (ix->codes, positions * m) || ! rd.getArray (ix->rowOfPos, positions)
        || ! rd.getArray (ix->idOfRow, rows) || ! rd.getArray (ix->removedRow, rows) || ! rd.getArray (ownHalves, own * dim32) || ! rd.atEnd())
        return err ("bad_format", "truncated arrays");
    // Structure: lists cover every position in order; every position names a row; flags are 0 or 1.
    if (off.front() != 0 || off.back() != positions || ! std::is_sorted (off.begin(), off.end()))
        return err ("bad_format", "list offsets are not consistent");
    for (auto r : ix->rowOfPos)
        if (r >= rows) return err ("bad_format", "a position names a row that does not exist");
    for (auto f : ix->removedRow)
        if (f > 1) return err ("bad_format", "a tombstone flag is not 0 or 1");
    ix->offsets.assign (off.begin(), off.end());
    ix->externalRows = std::move (externalRows);
    for (std::uint64_t r = 0; r < own; ++r)
        ix->ownRows.appendHalf (ix->idOfRow[(std::size_t) (extRows + r)], ownHalves.data() + r * dim32);
    ix->transposeCodebooks();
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
    ix->sortedIdsBuiltRows = ix->idOfRow.size();
    std::size_t removedPositions = 0;
    for (auto r : ix->rowOfPos)
        removedPositions += ix->removedRow[r];
    ix->removedIndexed = removedPositions;
    return R (std::move (ix));
}

} // namespace sv::similarity
