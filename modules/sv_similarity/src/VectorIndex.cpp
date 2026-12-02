#include "sv/similarity/VectorIndex.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace sv::similarity {

namespace {

inline bool better (const Neighbour& a, const Neighbour& b)
{
    return a.score > b.score || (a.score == b.score && a.id < b.id);
}

void normaliseRow (float* v, int dim)
{
    double ss = 0.0;
    for (int d = 0; d < dim; ++d)
        ss += (double) v[d] * (double) v[d];
    if (ss <= 0.0)
        return;
    const double inv = 1.0 / std::sqrt (ss);
    for (int d = 0; d < dim; ++d)
        v[d] = (float) ((double) v[d] * inv);
}

/** k distinct indices in [0, n), deterministic (partial Fisher-Yates on a SplitMix64 stream). */
std::vector<std::size_t> sampleDistinct (std::size_t n, std::size_t k, SplitMix64& rng)
{
    std::vector<std::size_t> idx (n);
    std::iota (idx.begin(), idx.end(), std::size_t { 0 });
    for (std::size_t i = 0; i < k; ++i)
        std::swap (idx[i], idx[i + (std::size_t) rng.below (n - i)]);
    idx.resize (k);
    return idx;
}

/** Index of the nearest of k centroids given transposed (dim x k) centroids. The loop over centroids is
    the inner one, so it vectorises; each distance is summed over dimensions in a fixed order. */
int nearestTransposed (const float* x, const float* ct, int dim, int k, float* dist)
{
    std::fill (dist, dist + k, 0.0f);
    for (int d = 0; d < dim; ++d)
    {
        const float xv = x[d];
        const float* row = ct + (std::size_t) d * (std::size_t) k;
        for (int c = 0; c < k; ++c)
        {
            const float t = xv - row[c];
            dist[c] += t * t;
        }
    }
    int best = 0;
    for (int c = 1; c < k; ++c)
        if (dist[c] < dist[best])
            best = c;
    return best;
}

std::vector<float> transpose (const float* m, int rows, int cols)
{
    std::vector<float> t ((std::size_t) rows * (std::size_t) cols);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
            t[(std::size_t) c * (std::size_t) rows + (std::size_t) r] = m[(std::size_t) r * (std::size_t) cols + (std::size_t) c];
    return t;
}

} // namespace

// ---- SplitMix64 ----------------------------------------------------------------------------------

std::uint64_t SplitMix64::next() noexcept
{
    state += 0x9E3779B97F4A7C15ull;
    std::uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

std::uint64_t SplitMix64::below (std::uint64_t n) noexcept
{
    if (n <= 1)
        return 0;
    const std::uint64_t threshold = (0 - n) % n;            // rejection sampling: no modulo bias
    for (;;)
    {
        const std::uint64_t r = next();
        if (r >= threshold)
            return r % n;
    }
}

// ---- TopK ----------------------------------------------------------------------------------------

void TopK::offer (ItemId id, float score)
{
    if (k_ == 0)
        return;
    const Neighbour n { id, score };
    if (heap.size() < k_)
    {
        heap.push_back (n);
        std::push_heap (heap.begin(), heap.end(), better);
        return;
    }
    if (better (n, heap.front()))
    {
        std::pop_heap (heap.begin(), heap.end(), better);
        heap.back() = n;
        std::push_heap (heap.begin(), heap.end(), better);
    }
}

std::vector<Neighbour> TopK::sorted() const
{
    auto out = heap;
    std::sort (out.begin(), out.end(), better);
    return out;
}

// ---- k-means -------------------------------------------------------------------------------------

std::vector<float> sphericalKMeans (const float* x, std::size_t n, int dim, int k, int iterations, std::uint64_t seed)
{
    if (k <= 0 || n < (std::size_t) k)
        throw std::invalid_argument ("sphericalKMeans: need at least k samples");
    SplitMix64 rng (seed);
    std::vector<float> C ((std::size_t) k * dim);
    const auto init = sampleDistinct (n, (std::size_t) k, rng);
    for (int c = 0; c < k; ++c)
        std::copy (x + init[(std::size_t) c] * dim, x + (init[(std::size_t) c] + 1) * dim, C.begin() + (std::ptrdiff_t) c * dim);
    std::vector<int> assign (n);
    std::vector<double> sums ((std::size_t) k * dim);
    std::vector<std::size_t> counts ((std::size_t) k);
    for (int it = 0; it < iterations; ++it)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const float* xi = x + i * dim;
            int best = 0;
            float bestScore = dot (xi, C.data(), dim);
            for (int c = 1; c < k; ++c)
            {
                const float s = dot (xi, C.data() + (std::size_t) c * dim, dim);
                if (s > bestScore) { bestScore = s; best = c; }
            }
            assign[i] = best;
        }
        std::fill (sums.begin(), sums.end(), 0.0);
        std::fill (counts.begin(), counts.end(), 0);
        for (std::size_t i = 0; i < n; ++i)
        {
            double* s = sums.data() + (std::size_t) assign[i] * dim;
            const float* xi = x + i * dim;
            for (int d = 0; d < dim; ++d)
                s[d] += xi[d];
            ++counts[(std::size_t) assign[i]];
        }
        for (int c = 0; c < k; ++c)
        {
            float* cc = C.data() + (std::size_t) c * dim;
            if (counts[(std::size_t) c] == 0)                 // empty list: restart it at a random sample
            {
                const float* xi = x + (std::size_t) rng.below (n) * dim;
                std::copy (xi, xi + dim, cc);
            }
            else
                for (int d = 0; d < dim; ++d)
                    cc[d] = (float) sums[(std::size_t) c * dim + (std::size_t) d];
            normaliseRow (cc, dim);
        }
    }
    return C;
}

std::vector<float> euclideanKMeans (const float* x, std::size_t n, int dim, int k, int iterations, std::uint64_t seed)
{
    if (k <= 0 || n < (std::size_t) k)
        throw std::invalid_argument ("euclideanKMeans: need at least k samples");
    SplitMix64 rng (seed);
    std::vector<float> C ((std::size_t) k * dim);
    const auto init = sampleDistinct (n, (std::size_t) k, rng);
    for (int c = 0; c < k; ++c)
        std::copy (x + init[(std::size_t) c] * dim, x + (init[(std::size_t) c] + 1) * dim, C.begin() + (std::ptrdiff_t) c * dim);
    std::vector<int> assign (n);
    std::vector<double> sums ((std::size_t) k * dim);
    std::vector<std::size_t> counts ((std::size_t) k);
    for (int it = 0; it < iterations; ++it)
    {
        const auto CT = transpose (C.data(), k, dim);
        std::vector<float> dist ((std::size_t) k);
        for (std::size_t i = 0; i < n; ++i)
            assign[i] = nearestTransposed (x + i * dim, CT.data(), dim, k, dist.data());
        std::fill (sums.begin(), sums.end(), 0.0);
        std::fill (counts.begin(), counts.end(), 0);
        for (std::size_t i = 0; i < n; ++i)
        {
            double* s = sums.data() + (std::size_t) assign[i] * dim;
            const float* xi = x + i * dim;
            for (int d = 0; d < dim; ++d)
                s[d] += xi[d];
            ++counts[(std::size_t) assign[i]];
        }
        for (int c = 0; c < k; ++c)
        {
            float* cc = C.data() + (std::size_t) c * dim;
            if (counts[(std::size_t) c] == 0)
            {
                const float* xi = x + (std::size_t) rng.below (n) * dim;
                std::copy (xi, xi + dim, cc);
            }
            else
                for (int d = 0; d < dim; ++d)
                    cc[d] = (float) (sums[(std::size_t) c * dim + (std::size_t) d] / (double) counts[(std::size_t) c]);
        }
    }
    return C;
}

// ---- BruteForceIndex ------------------------------------------------------------------------------

BruteForceIndex::BruteForceIndex (int dimension) : store (dimension) {}

void BruteForceIndex::add (ItemId id, const float* unitVector)
{
    remove (id);                                              // re-adding an id replaces its vector
    rowOf[id] = store.rows();
    store.append (id, unitVector);
    removed.push_back (0);
}

bool BruteForceIndex::remove (ItemId id)
{
    const auto it = rowOf.find (id);
    if (it == rowOf.end() || removed[it->second])
        return false;
    removed[it->second] = 1;
    ++removedCount;
    rowOf.erase (it);
    return true;
}

void BruteForceIndex::mergeDelta()
{
    if (removedCount == 0)
        return;
    VectorStore kept (store.dimension());
    kept.reserve (store.rows() - removedCount);
    rowOf.clear();
    for (std::size_t r = 0; r < store.rows(); ++r)
        if (! removed[r])
        {
            rowOf[store.id (r)] = kept.rows();
            kept.appendHalf (store.id (r), store.row (r));
        }
    store = std::move (kept);
    removed.assign (store.rows(), 0);
    removedCount = 0;
}

std::vector<Neighbour> BruteForceIndex::search (const float* query, const SearchParams& params) const
{
    if (params.k <= 0)
        return {};
    TopK top ((std::size_t) params.k);
    const int dim = store.dimension();
    for (std::size_t r = 0; r < store.rows(); ++r)
    {
        if (removed[r] || store.id (r) == params.exclude)
            continue;
        top.offer (store.id (r), dotHalf (query, store.row (r), dim));
    }
    return top.sorted();
}

std::size_t BruteForceIndex::memoryBytes() const
{
    return store.memoryBytes() + removed.capacity() + rowOf.bucket_count() * sizeof (void*) + rowOf.size() * (sizeof (ItemId) + sizeof (std::size_t) + 2 * sizeof (void*));
}

// ---- IvfPqIndex ----------------------------------------------------------------------------------

IvfPqIndex::IvfPqIndex (int dimension, IvfPqParams params)
    : dim (dimension), dsub (0), p (params), ownRows (dimension), delta (dimension)
{
    if (dim <= 0 || p.m <= 0 || dim % p.m != 0)
        throw std::invalid_argument ("IvfPqIndex: dimension must be a positive multiple of m");
    if (p.nlist <= 0)
        throw std::invalid_argument ("IvfPqIndex: nlist must be positive");
    dsub = dim / p.m;
}

void IvfPqIndex::train (const float* sample, std::size_t n)
{
    centroids = sphericalKMeans (sample, n, dim, p.nlist, p.coarseIterations, p.seed);
    std::vector<float> residual (n * (std::size_t) dim);
    for (std::size_t i = 0; i < n; ++i)
    {
        const float* xi = sample + i * dim;
        int best = 0;
        float bestScore = dot (xi, centroids.data(), dim);
        for (int c = 1; c < p.nlist; ++c)
        {
            const float s = dot (xi, centroids.data() + (std::size_t) c * dim, dim);
            if (s > bestScore) { bestScore = s; best = c; }
        }
        const float* cc = centroids.data() + (std::size_t) best * dim;
        for (int d = 0; d < dim; ++d)
            residual[i * dim + (std::size_t) d] = xi[d] - cc[d];
    }
    codebooks.assign ((std::size_t) p.m * 256 * dsub, 0.0f);
    std::vector<float> sub (n * (std::size_t) dsub);
    for (int j = 0; j < p.m; ++j)
    {
        for (std::size_t i = 0; i < n; ++i)
            std::copy (residual.begin() + (std::ptrdiff_t) (i * dim + (std::size_t) (j * dsub)),
                       residual.begin() + (std::ptrdiff_t) (i * dim + (std::size_t) ((j + 1) * dsub)), sub.begin() + (std::ptrdiff_t) (i * dsub));
        const auto cb = euclideanKMeans (sub.data(), n, dsub, 256, p.pqIterations, p.seed + 1 + (std::uint64_t) j);
        std::copy (cb.begin(), cb.end(), codebooks.begin() + (std::ptrdiff_t) ((std::size_t) j * 256 * dsub));
    }
    transposeCodebooks();
}

void IvfPqIndex::transposeCodebooks()
{
    codebooksT.assign (codebooks.size(), 0.0f);
    for (int j = 0; j < p.m; ++j)
    {
        const auto t = transpose (codebooks.data() + (std::size_t) j * 256 * dsub, 256, dsub);
        std::copy (t.begin(), t.end(), codebooksT.begin() + (std::ptrdiff_t) ((std::size_t) j * 256 * dsub));
    }
}

void IvfPqIndex::setExternalRows (std::shared_ptr<const RowSource> rows)
{
    if (rows && rows->dimension() != dim)
        throw std::invalid_argument ("IvfPqIndex: row source dimension differs");
    externalRows = std::move (rows);
}

void IvfPqIndex::encodeOne (const float* v, std::int32_t& list, std::uint8_t* code) const
{
    int best = 0;
    float bestScore = dot (v, centroids.data(), dim);
    for (int c = 1; c < p.nlist; ++c)
    {
        const float s = dot (v, centroids.data() + (std::size_t) c * dim, dim);
        if (s > bestScore) { bestScore = s; best = c; }
    }
    list = best;
    const float* cc = centroids.data() + (std::size_t) best * dim;
    float r[64];                                              // dsub <= 64 is required below
    float dist[256];
    for (int j = 0; j < p.m; ++j)
    {
        for (int d = 0; d < dsub; ++d)
            r[d] = v[j * dsub + d] - cc[j * dsub + d];
        code[j] = (std::uint8_t) nearestTransposed (r, codebooksT.data() + (std::size_t) j * 256 * dsub, dsub, 256, dist);
    }
}

void IvfPqIndex::encodeBatch (const float* vectors, const ItemId* ids, std::size_t n)
{
    if (! trained())
        throw std::logic_error ("IvfPqIndex: train before encodeBatch");
    if (dsub > 64)
        throw std::invalid_argument ("IvfPqIndex: dimension / m must be at most 64");
    const std::size_t base = stagedList.size();
    stagedList.resize (base + n);
    stagedCodes.resize ((base + n) * (std::size_t) p.m);
    for (std::size_t i = 0; i < n; ++i)
    {
        encodeOne (vectors + i * dim, stagedList[base + i], stagedCodes.data() + (base + i) * (std::size_t) p.m);
        const auto row = (std::uint32_t) idOfRow.size();
        if (! externalRows)
            ownRows.append (ids[i], vectors + i * dim);
        (void) row;
        idOfRow.push_back (ids[i]);
        removedRow.push_back (0);
    }
}

void IvfPqIndex::rebuildIdIndex (std::vector<std::pair<ItemId, std::uint32_t>> fresh)
{
    // Live ids, ascending, with their rows: the previous sorted live entries (removed ones dropped) merged
    // with `fresh` (sorted here). 12 bytes per item, no hash table.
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
            throw std::invalid_argument ("IvfPqIndex: duplicate item id " + std::to_string (id));
        ids.push_back (id);
        rows.push_back (row);
        (takeOld ? i : j) += 1;
    }
    sortedIds = std::move (ids);
    sortedRows = std::move (rows);
}

std::optional<std::uint32_t> IvfPqIndex::liveRowOf (ItemId id) const
{
    const auto it = std::lower_bound (sortedIds.begin(), sortedIds.end(), id);
    if (it == sortedIds.end() || *it != id)
        return std::nullopt;
    const auto row = sortedRows[(std::size_t) (it - sortedIds.begin())];
    return removedRow[row] ? std::nullopt : std::optional<std::uint32_t> (row);
}

void IvfPqIndex::layout()
{
    // Staged entries: rows in insertion order with their list and code. Positions are grouped by list,
    // in row order within a list.
    const std::size_t n = stagedList.size();
    offsets.assign ((std::size_t) p.nlist + 1, 0);
    for (std::size_t i = 0; i < n; ++i)
        ++offsets[(std::size_t) stagedList[i] + 1];
    for (int l = 0; l < p.nlist; ++l)
        offsets[(std::size_t) l + 1] += offsets[(std::size_t) l];
    std::vector<std::size_t> fill (offsets.begin(), offsets.end() - 1);
    codes.assign (n * (std::size_t) p.m, 0);
    rowOfPos.assign (n, 0);
    for (std::size_t i = 0; i < n; ++i)
    {
        const std::size_t pos = fill[(std::size_t) stagedList[i]]++;
        std::copy (stagedCodes.begin() + (std::ptrdiff_t) (i * p.m), stagedCodes.begin() + (std::ptrdiff_t) ((i + 1) * p.m),
                   codes.begin() + (std::ptrdiff_t) (pos * p.m));
        rowOfPos[pos] = stagedRows.empty() ? (std::uint32_t) i : stagedRows[i];
    }
    std::vector<std::int32_t>().swap (stagedList);
    std::vector<std::uint8_t>().swap (stagedCodes);
    std::vector<std::uint32_t>().swap (stagedRows);
    removedIndexed = 0;
}

void IvfPqIndex::finishBuild()
{
    std::vector<std::pair<ItemId, std::uint32_t>> fresh;
    fresh.reserve (idOfRow.size());
    for (std::size_t r = sortedIdsBuiltRows; r < idOfRow.size(); ++r)
        fresh.emplace_back (idOfRow[r], (std::uint32_t) r);
    rebuildIdIndex (std::move (fresh));        // throws on a duplicate id
    sortedIdsBuiltRows = idOfRow.size();
    layout();
}

std::size_t IvfPqIndex::size() const
{
    return (rowOfPos.size() - removedIndexed) + (delta.rows() - removedDeltaCount);
}

void IvfPqIndex::add (ItemId id, const float* unitVector)
{
    remove (id);
    deltaRowOfId[id] = delta.rows();
    delta.append (id, unitVector);
    removedDelta.push_back (0);
}

bool IvfPqIndex::remove (ItemId id)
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
        ++removedIndexed;
        return true;
    }
    return false;
}

void IvfPqIndex::mergeDelta()
{
    // Rebuild the list layout from the live indexed positions and the live delta entries. Removed
    // positions are dropped from the lists (their rows stay unreferenced in the row source).
    std::vector<std::int32_t> list;
    std::vector<std::uint8_t> code;
    std::vector<std::uint32_t> rows;
    const std::size_t live = size();
    list.reserve (live);
    code.reserve (live * (std::size_t) p.m);
    rows.reserve (live);
    for (int l = 0; l < p.nlist && ! offsets.empty(); ++l)
        for (std::size_t pos = offsets[(std::size_t) l]; pos < offsets[(std::size_t) l + 1]; ++pos)
        {
            if (removedRow[rowOfPos[pos]])
                continue;
            list.push_back (l);
            code.insert (code.end(), codes.begin() + (std::ptrdiff_t) (pos * p.m), codes.begin() + (std::ptrdiff_t) ((pos + 1) * p.m));
            rows.push_back (rowOfPos[pos]);
        }
    std::vector<float> v ((std::size_t) dim);
    std::vector<std::uint8_t> c ((std::size_t) p.m);
    std::vector<std::pair<ItemId, std::uint32_t>> fresh;
    const std::size_t extRows = externalRows ? externalRows->rows() : 0;
    for (std::size_t r = 0; r < delta.rows(); ++r)
    {
        if (removedDelta[r])
            continue;
        halfToFloat (delta.row (r), v.data(), (std::size_t) dim);
        std::int32_t l = 0;
        encodeOne (v.data(), l, c.data());
        list.push_back (l);
        code.insert (code.end(), c.begin(), c.end());
        const auto row = (std::uint32_t) (extRows + ownRows.rows());
        ownRows.appendHalf (delta.id (r), delta.row (r));
        // Row numbering: external rows first, then own rows. Without an external source extRows is 0.
        if (externalRows && idOfRow.size() < extRows)
            idOfRow.resize (extRows, -1), removedRow.resize (extRows, 1);
        idOfRow.push_back (delta.id (r));
        removedRow.push_back (0);
        fresh.emplace_back (delta.id (r), row);
        rows.push_back (row);
    }
    rebuildIdIndex (std::move (fresh));
    sortedIdsBuiltRows = idOfRow.size();
    delta.clear();
    removedDelta.clear();
    deltaRowOfId = {};
    removedDeltaCount = 0;
    stagedList = std::move (list);
    stagedCodes = std::move (code);
    stagedRows = std::move (rows);
    layout();
}

std::vector<Neighbour> IvfPqIndex::search (const float* query, const SearchParams& params) const
{
    if (params.k <= 0)
        return {};
    TopK result ((std::size_t) params.k);
    std::vector<std::uint16_t> buf ((std::size_t) dim);
    const std::size_t extRows = externalRows ? externalRows->rows() : 0;
    auto exactRow = [&] (std::uint32_t row) -> float
    {
        if (row < extRows)
        {
            externalRows->readRow (row, buf.data());
            return dotHalf (query, buf.data(), dim);
        }
        return dotHalf (query, ownRows.row (row - extRows), dim);
    };

    if (trained() && ! offsets.empty() && ! rowOfPos.empty())
    {
        // 1. Coarse lists.
        std::vector<std::pair<float, int>> coarse ((std::size_t) p.nlist);
        for (int l = 0; l < p.nlist; ++l)
            coarse[(std::size_t) l] = { dot (query, centroids.data() + (std::size_t) l * dim, dim), l };
        const int nprobe = std::clamp (params.nprobe, 1, p.nlist);
        std::partial_sort (coarse.begin(), coarse.begin() + nprobe, coarse.end(),
                           [] (const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        // 2. Distance tables: lut[j][c] = <query part j, codeword c of sub-quantiser j>.
        std::vector<float> lut ((std::size_t) p.m * 256);
        for (int j = 0; j < p.m; ++j)
            for (int c = 0; c < 256; ++c)
                lut[(std::size_t) j * 256 + (std::size_t) c] = dot (query + j * dsub, codebooks.data() + ((std::size_t) j * 256 + (std::size_t) c) * dsub, dsub);
        // 3. Approximate scores, best `rerank` candidates (positions).
        TopK candidates ((std::size_t) std::max (params.rerank, params.k));
        for (int i = 0; i < nprobe; ++i)
        {
            const int l = coarse[(std::size_t) i].second;
            const float base = coarse[(std::size_t) i].first;
            for (std::size_t pos = offsets[(std::size_t) l]; pos < offsets[(std::size_t) l + 1]; ++pos)
            {
                const std::uint32_t row = rowOfPos[pos];
                if (removedRow[row] || idOfRow[row] == params.exclude)
                    continue;
                const std::uint8_t* cd = codes.data() + pos * (std::size_t) p.m;
                float s = base;
                for (int j = 0; j < p.m; ++j)
                    s += lut[(std::size_t) j * 256 + cd[j]];
                candidates.offer ((ItemId) pos, s);
            }
        }
        // 4. Exact re-rank.
        for (const auto& c : candidates.sorted())
        {
            const std::uint32_t row = rowOfPos[(std::size_t) c.id];
            result.offer (idOfRow[row], exactRow (row));
        }
    }
    // 5. Delta list, exact.
    for (std::size_t r = 0; r < delta.rows(); ++r)
        if (! removedDelta[r] && delta.id (r) != params.exclude)
            result.offer (delta.id (r), dotHalf (query, delta.row (r), dim));
    return result.sorted();
}

IvfPqIndex::Stats IvfPqIndex::stats() const
{
    Stats s;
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

std::size_t IvfPqIndex::memoryBytes() const
{
    // The delta map's size is estimated from its entries and buckets (libstdc++ node layout, approximate).
    const std::size_t maps = deltaRowOfId.bucket_count() * sizeof (void*)
                           + deltaRowOfId.size() * (sizeof (ItemId) + sizeof (std::size_t) + 2 * sizeof (void*))
                           + sortedIds.capacity() * sizeof (ItemId) + sortedRows.capacity() * sizeof (std::uint32_t);
    return centroids.capacity() * sizeof (float) + (codebooks.capacity() + codebooksT.capacity()) * sizeof (float)
         + offsets.capacity() * sizeof (std::size_t) + codes.capacity() + rowOfPos.capacity() * sizeof (std::uint32_t)
         + idOfRow.capacity() * sizeof (ItemId) + removedRow.capacity() + maps
         + ownRows.memoryBytes() + delta.memoryBytes() + removedDelta.capacity();
}

} // namespace sv::similarity
