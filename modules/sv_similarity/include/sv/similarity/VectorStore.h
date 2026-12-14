#pragma once
// Float16 vector storage and the exact dot-product kernels (Stream E, ADR draft E2).
//
// Embeddings are stored as IEEE-754 binary16 (doc 08: float16 BLOBs). Conversions are exact and
// portable: float -> half rounds to nearest, ties to even (the same results as NumPy's astype(float16));
// half -> float is exact and produces no denormal floats, so it is unaffected by flush-to-zero modes.
//
// The kernels use 16 independent lane accumulators, so a compiler can vectorise them without reassociating
// floating-point sums (no -ffast-math, which the project forbids); the summation order is fixed, so results
// are identical with or without vectorisation. VectorStore.cpp is compiled without floating-point
// contraction (no fused multiply-add), so the same bits come out on every platform. On x86-64 with F16C,
// dotHalf and halfToFloat use the hardware conversion (chosen at run time; SV_SIMILARITY_NO_F16C=1 in the
// environment forces the portable path): the same bits as the portable kernels, which stay available.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sv::similarity {

using ItemId = std::int64_t;

std::uint16_t floatToHalf (float f) noexcept;
float halfToFloat (std::uint16_t h) noexcept;
void floatToHalf (const float* in, std::uint16_t* out, std::size_t n) noexcept;
void halfToFloat (const std::uint16_t* in, float* out, std::size_t n) noexcept;

/** Exact (fixed-order) dot products. */
float dot (const float* a, const float* b, int dim) noexcept;
float dotHalf (const float* q, const std::uint16_t* row, int dim) noexcept;
/** The portable kernels, which dotHalf and halfToFloat use without F16C (for the equality tests). */
float dotHalfPortable (const float* q, const std::uint16_t* row, int dim) noexcept;
void halfToFloatPortable (const std::uint16_t* in, float* out, std::size_t n) noexcept;
/** Whether dotHalf and halfToFloat use the F16C path on this machine. */
bool dotHalfUsesF16c() noexcept;
/** Squared Euclidean distance (used by the PQ trainer). */
float squaredDistance (const float* a, const float* b, int dim) noexcept;

/** Something that can return stored float16 rows by row index (memory or file). Implementations are
    safe to read from several threads at once. */
class RowSource
{
public:
    virtual ~RowSource() = default;
    virtual int dimension() const = 0;
    virtual std::size_t rows() const = 0;
    /** Copies row `r` (dimension() halves) into `out`. */
    virtual void readRow (std::size_t r, std::uint16_t* out) const = 0;
    /** Copies rows [first, first + count) into `out` (count * dimension() halves). */
    virtual void readRows (std::size_t first, std::size_t count, std::uint16_t* out) const
    {
        for (std::size_t i = 0; i < count; ++i)
            readRow (first + i, out + i * (std::size_t) dimension());
    }
};

/** In-memory float16 rows with their item ids, in insertion order. */
class VectorStore final : public RowSource
{
public:
    explicit VectorStore (int dimension);
    int dimension() const override { return dim; }
    std::size_t rows() const override { return ids_.size(); }
    void readRow (std::size_t r, std::uint16_t* out) const override;
    void readRows (std::size_t first, std::size_t count, std::uint16_t* out) const override;

    void reserve (std::size_t n);
    /** Appends one vector (converted to float16). */
    void append (ItemId id, const float* v);
    void appendHalf (ItemId id, const std::uint16_t* h);
    const std::uint16_t* row (std::size_t r) const { return data.data() + r * (std::size_t) dim; }
    ItemId id (std::size_t r) const { return ids_[r]; }
    const std::vector<ItemId>& ids() const { return ids_; }
    void clear();
    std::size_t memoryBytes() const { return data.capacity() * sizeof (std::uint16_t) + ids_.capacity() * sizeof (ItemId); }

    /** Cache file: magic "SVVS", version 1, dimension, row count, ids, halves, xxh3-128 of everything
        before the checksum. load() rejects a file whose header or checksum does not match. */
    bool save (const std::filesystem::path& file, std::string* error = nullptr) const;
    static bool load (const std::filesystem::path& file, VectorStore& out, std::string* error = nullptr);

private:
    int dim;
    std::vector<std::uint16_t> data;
    std::vector<ItemId> ids_;
};

/** Read-only float16 rows in a raw file (row-major, little-endian halves, no header), read on demand with
    positional reads (POSIX pread; Windows ReadFile with an offset), safe from several threads at once.
    Used to re-rank from a vector file without holding it in memory.

    Replacing a file a reader holds (the rule for the cache manager, and why it works on every platform):
    vector and index files are immutable once written. A new version is written under a new name, then
    the record (ann_indexes.rel_path) is switched, and only then is the old file deleted. A reader that
    still holds the old file keeps reading the old rows until it is closed; the deletion is not refused:
    on POSIX the name goes and the open file lives on; on Windows the file is opened with
    FILE_SHARE_READ | FILE_SHARE_DELETE, so a delete is allowed while it is open. FILE_SHARE_WRITE is not
    given: nobody may write to a file while a reader holds it. A path is never reused for other contents
    while a reader may hold it. Tested in test_vector_store.cpp. */
/** A float16 vector file (the VectorFile layout) mapped into memory read-only, so an index can use its rows in
    place instead of holding a second copy: the rows then live in the page cache, which the system can reclaim,
    not on the heap. POSIX: mmap. Where mapping is not written (Windows, for now) the rows are read into memory
    once and mapped() is false: the same rows and answers, without the memory saving. The file must not be
    changed or truncated while it is mapped. */
class MappedVectorFile final : public RowSource
{
public:
    MappedVectorFile (const std::filesystem::path& file, int dimension);
    ~MappedVectorFile() override;
    MappedVectorFile (const MappedVectorFile&) = delete;
    MappedVectorFile& operator= (const MappedVectorFile&) = delete;
    /** False for a missing or empty file, or one whose size is not a whole number of rows. */
    bool ok() const { return base != nullptr; }
    bool mapped() const { return isMapped; }
    int dimension() const override { return dim; }
    std::size_t rows() const override { return nrows; }
    const std::uint16_t* row (std::size_t r) const { return base + r * (std::size_t) dim; }
    void readRow (std::size_t r, std::uint16_t* out) const override;

private:
    int dim;
    std::size_t nrows = 0, bytes = 0;
    const std::uint16_t* base = nullptr;
    bool isMapped = false;
    std::vector<std::uint16_t> copy;     // where nothing is mapped
};

class VectorFile final : public RowSource
{
public:
    VectorFile (const std::filesystem::path& file, int dimension);
    ~VectorFile() override;
    VectorFile (const VectorFile&) = delete;
    VectorFile& operator= (const VectorFile&) = delete;
    bool ok() const { return fd >= 0 || handle != nullptr; }
    int dimension() const override { return dim; }
    std::size_t rows() const override { return nrows; }
    void readRow (std::size_t r, std::uint16_t* out) const override;
    /** Reads rows [first, first + count) in one go. */
    void readRows (std::size_t first, std::size_t count, std::uint16_t* out) const override;

private:
    int dim;
    std::size_t nrows = 0;
    int fd = -1;              // POSIX
    void* handle = nullptr;   // Windows HANDLE (opened with FILE_SHARE_READ | FILE_SHARE_DELETE)
};

} // namespace sv::similarity
