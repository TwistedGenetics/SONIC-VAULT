#include "sv/similarity/VectorStore.h"
#include "sv/core/Hash.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>

#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define SV_SIMILARITY_F16C_DISPATCH 1
#endif

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sv::similarity {

namespace {
inline std::uint32_t bitsOf (float f) { std::uint32_t u; std::memcpy (&u, &f, 4); return u; }
inline float floatOf (std::uint32_t u) { float f; std::memcpy (&f, &u, 4); return f; }
constexpr int lanes = 16;

inline std::uint16_t f2h (float f) noexcept
{
    const std::uint32_t x = bitsOf (f);
    const std::uint32_t sign = (x >> 16) & 0x8000u;
    const std::uint32_t a = x & 0x7fffffffu;
    if (a >= 0x7f800000u)                                   // infinity or NaN (NaN keeps a quiet payload)
        return (std::uint16_t) (sign | 0x7c00u | (a > 0x7f800000u ? (0x200u | ((a >> 13) & 0x3ffu)) : 0u));
    if (a >= 0x477ff000u)                                   // >= 65520 rounds to infinity
        return (std::uint16_t) (sign | 0x7c00u);
    if (a >= 0x38800000u)                                   // normal half: rebias, round to nearest even
    {
        std::uint32_t h = (a - 0x38000000u) >> 13;
        const std::uint32_t rem = a & 0x1fffu;
        if (rem > 0x1000u || (rem == 0x1000u && (h & 1u)))
            ++h;
        return (std::uint16_t) (sign | h);
    }
    if (a < 0x33000000u)                                    // below 2^-25: zero
        return (std::uint16_t) sign;
    const std::uint32_t e = a >> 23;                        // subnormal half
    const std::uint32_t mant = (a & 0x7fffffu) | 0x800000u;
    const std::uint32_t shift = 126u - e;                   // 14 .. 24
    std::uint32_t h = mant >> shift;
    const std::uint32_t rem = mant & ((1u << shift) - 1u);
    const std::uint32_t half = 1u << (shift - 1u);
    if (rem > half || (rem == half && (h & 1u)))
        ++h;
    return (std::uint16_t) (sign | h);
}

inline float h2f (std::uint16_t h) noexcept
{
    // Branch-free mask selects (vectorisable). Normal: rebias the exponent. Subnormal: em * 2^-24, which
    // is a normal float, so flush-to-zero cannot change it. Infinity/NaN: all-ones exponent.
    const std::uint32_t sign = (std::uint32_t) (h & 0x8000u) << 16;
    const std::uint32_t em = h & 0x7fffu;
    const std::uint32_t normal = (em << 13) + 0x38000000u;
    const std::uint32_t sub = bitsOf ((float) (std::int32_t) em * 5.9604644775390625e-8f);
    const std::uint32_t special = (em << 13) | 0x7f800000u;
    const std::uint32_t isSub = 0u - (std::uint32_t) (em < 0x0400u);
    const std::uint32_t isSpecial = 0u - (std::uint32_t) (em >= 0x7c00u);
    std::uint32_t r = (normal & ~isSub) | (sub & isSub);
    r = (r & ~isSpecial) | (special & isSpecial);
    return floatOf (r | sign);
}

} // namespace

// The exported conversions wrap internal inline helpers: in a position-independent library GCC does not
// inline an exported function into its callers (semantic interposition), which kept the kernels scalar.
std::uint16_t floatToHalf (float f) noexcept { return f2h (f); }
float halfToFloat (std::uint16_t h) noexcept { return h2f (h); }

void floatToHalf (const float* in, std::uint16_t* out, std::size_t n) noexcept
{
    for (std::size_t i = 0; i < n; ++i)
        out[i] = f2h (in[i]);
}

namespace {
void halfToFloatGeneric (const std::uint16_t* in, float* out, std::size_t n) noexcept
{
    for (std::size_t i = 0; i < n; ++i)
        out[i] = h2f (in[i]);
}
} // namespace

// Every kernel puts element d in lane d % 16 and sums each lane in increasing d, then the lanes in order:
// the result does not depend on whether, or how widely, the compiler vectorises.

float dot (const float* __restrict a, const float* __restrict b, int dim) noexcept
{
    float acc[lanes] = {};
    int d = 0;
    for (; d + lanes <= dim; d += lanes)
        for (int j = 0; j < lanes; ++j)
            acc[j] += a[d + j] * b[d + j];
    for (int j = 0; d < dim; ++d, ++j)
        acc[j] += a[d] * b[d];
    float s = 0.0f;
    for (int j = 0; j < lanes; ++j)
        s += acc[j];
    return s;
}

namespace {
float dotHalfGeneric (const float* __restrict q, const std::uint16_t* __restrict row, int dim) noexcept
{
    // Converts 64 halves at a time into a local buffer (a simple loop that vectorises), then multiplies.
    constexpr int block = 64;
    float acc[lanes] = {};
    float buf[block];
    int d = 0;
    for (; d + block <= dim; d += block)
    {
        for (int k = 0; k < block; ++k)
            buf[k] = h2f (row[d + k]);
        for (int b = 0; b < block; b += lanes)
            for (int j = 0; j < lanes; ++j)
                acc[j] += q[d + b + j] * buf[b + j];
    }
    const int rest = dim - d;                                  // d is a multiple of 16 here
    for (int k = 0; k < rest; ++k)
        buf[k] = h2f (row[d + k]);
    for (int k = 0; k < rest; ++k)
        acc[k % lanes] += q[d + k] * buf[k];
    float s = 0.0f;
    for (int j = 0; j < lanes; ++j)
        s += acc[j];
    return s;
}
} // namespace

// ---- x86-64 with F16C: the same kernels with the hardware conversion, chosen at run time -----------------
// The build targets baseline x86-64 (SSE2), whose half -> float conversion is the bit manipulation above, so
// it dominated dotHalf. F16C (Intel Ivy Bridge and later, AMD Piledriver and later) converts exactly, as the
// software does, for every finite value, infinity and quiet NaN (a signalling NaN comes back quiet; stored
// vectors are finite). The F16C dot keeps the 16 lanes of the generic kernel, two AVX registers of 8, and
// their summation order, with separate multiplies and adds (no FMA is enabled for it), so it returns the
// same bits as dotHalfGeneric. The choice is made once, from the CPU's feature flags.
#if SV_SIMILARITY_F16C_DISPATCH
namespace {
__attribute__ ((target ("avx,f16c"))) void halfToFloatF16c (const std::uint16_t* in, float* out, std::size_t n) noexcept
{
    std::size_t i = 0;
    for (; i + 8 <= n; i += 8)
        _mm256_storeu_ps (out + i, _mm256_cvtph_ps (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (in + i))));
    for (; i < n; ++i)
        out[i] = h2f (in[i]);
}

__attribute__ ((target ("avx,f16c"))) float dotHalfF16c (const float* __restrict q, const std::uint16_t* __restrict row, int dim) noexcept
{
    __m256 lo = _mm256_setzero_ps(), hi = _mm256_setzero_ps();     // lanes 0-7 and 8-15
    int d = 0;
    for (; d + lanes <= dim; d += lanes)
    {
        const __m256 h0 = _mm256_cvtph_ps (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (row + d)));
        const __m256 h1 = _mm256_cvtph_ps (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (row + d + 8)));
        lo = _mm256_add_ps (lo, _mm256_mul_ps (_mm256_loadu_ps (q + d), h0));
        hi = _mm256_add_ps (hi, _mm256_mul_ps (_mm256_loadu_ps (q + d + 8), h1));
    }
    float acc[lanes];
    _mm256_storeu_ps (acc, lo);
    _mm256_storeu_ps (acc + 8, hi);
    for (int j = 0; d < dim; ++d, ++j)
        acc[j] += q[d] * h2f (row[d]);
    float s = 0.0f;
    for (int j = 0; j < lanes; ++j)
        s += acc[j];
    return s;
}

bool hasF16c() noexcept
{
    static const bool yes = []
    {
        __builtin_cpu_init();
        return __builtin_cpu_supports ("avx") && __builtin_cpu_supports ("f16c") && std::getenv ("SV_SIMILARITY_NO_F16C") == nullptr;
    }();
    return yes;
}
} // namespace

void halfToFloat (const std::uint16_t* in, float* out, std::size_t n) noexcept
{
    if (hasF16c())
        halfToFloatF16c (in, out, n);
    else
        halfToFloatGeneric (in, out, n);
}

float dotHalf (const float* q, const std::uint16_t* row, int dim) noexcept
{
    return hasF16c() ? dotHalfF16c (q, row, dim) : dotHalfGeneric (q, row, dim);
}

bool dotHalfUsesF16c() noexcept { return hasF16c(); }
#else
void halfToFloat (const std::uint16_t* in, float* out, std::size_t n) noexcept { halfToFloatGeneric (in, out, n); }
float dotHalf (const float* q, const std::uint16_t* row, int dim) noexcept { return dotHalfGeneric (q, row, dim); }
bool dotHalfUsesF16c() noexcept { return false; }
#endif

float dotHalfPortable (const float* q, const std::uint16_t* row, int dim) noexcept { return dotHalfGeneric (q, row, dim); }
void halfToFloatPortable (const std::uint16_t* in, float* out, std::size_t n) noexcept { halfToFloatGeneric (in, out, n); }

float squaredDistance (const float* __restrict a, const float* __restrict b, int dim) noexcept
{
    float acc[lanes] = {};
    int d = 0;
    for (; d + lanes <= dim; d += lanes)
        for (int j = 0; j < lanes; ++j)
        {
            const float t = a[d + j] - b[d + j];
            acc[j] += t * t;
        }
    for (int j = 0; d < dim; ++d, ++j)
    {
        const float t = a[d] - b[d];
        acc[j] += t * t;
    }
    float s = 0.0f;
    for (int j = 0; j < lanes; ++j)
        s += acc[j];
    return s;
}

// ---- VectorStore ---------------------------------------------------------------------------------

VectorStore::VectorStore (int dimension) : dim (dimension) {}

void VectorStore::readRow (std::size_t r, std::uint16_t* out) const
{
    std::memcpy (out, row (r), (std::size_t) dim * sizeof (std::uint16_t));
}

void VectorStore::readRows (std::size_t first, std::size_t count, std::uint16_t* out) const
{
    std::memcpy (out, row (first), count * (std::size_t) dim * sizeof (std::uint16_t));
}

void VectorStore::reserve (std::size_t n)
{
    data.reserve (n * (std::size_t) dim);
    ids_.reserve (n);
}

void VectorStore::append (ItemId id, const float* v)
{
    const auto at = data.size();
    data.resize (at + (std::size_t) dim);
    floatToHalf (v, data.data() + at, (std::size_t) dim);
    ids_.push_back (id);
}

void VectorStore::appendHalf (ItemId id, const std::uint16_t* h)
{
    data.insert (data.end(), h, h + dim);
    ids_.push_back (id);
}

MappedVectorFile::MappedVectorFile (const std::filesystem::path& file, int dimension) : dim (dimension)
{
    std::error_code ec;
    const auto size = (std::size_t) std::filesystem::file_size (file, ec);
    const std::size_t rowBytes = (std::size_t) (dim > 0 ? dim : 1) * sizeof (std::uint16_t);
    if (ec || dim <= 0 || size == 0 || size % rowBytes != 0)
        return;
#if defined(_WIN32)
    copy.resize (size / sizeof (std::uint16_t));
    std::ifstream in (file, std::ios::binary);
    if (! in.read (reinterpret_cast<char*> (copy.data()), (std::streamsize) size))
    {
        copy.clear();
        return;
    }
    base = copy.data();
#else
    const int fd = ::open (file.c_str(), O_RDONLY);
    if (fd < 0)
        return;
    void* m = ::mmap (nullptr, size, PROT_READ, MAP_SHARED, fd, 0);
    ::close (fd);                                  // the mapping keeps the file
    if (m == MAP_FAILED)
        return;
    base = static_cast<const std::uint16_t*> (m);
    isMapped = true;
#endif
    bytes = size;
    nrows = size / rowBytes;
}

MappedVectorFile::~MappedVectorFile()
{
#if ! defined(_WIN32)
    if (isMapped)
        ::munmap (const_cast<std::uint16_t*> (base), bytes);
#endif
}

void MappedVectorFile::readRow (std::size_t r, std::uint16_t* out) const
{
    std::memcpy (out, row (r), (std::size_t) dim * sizeof (std::uint16_t));
}

void VectorStore::clear()
{
    data.clear();
    ids_.clear();
}

namespace {
constexpr char storeMagic[4] = { 'S', 'V', 'V', 'S' };
constexpr std::uint32_t storeVersion = 1;
}

bool VectorStore::save (const std::filesystem::path& file, std::string* error) const
{
    std::string buf;
    buf.append (storeMagic, 4);
    auto put = [&buf] (const void* p, std::size_t n) { buf.append (static_cast<const char*> (p), n); };
    const std::uint32_t version = storeVersion, d = (std::uint32_t) dim;
    const std::uint64_t n = ids_.size();
    put (&version, 4); put (&d, 4); put (&n, 8);
    put (ids_.data(), ids_.size() * sizeof (ItemId));
    put (data.data(), data.size() * sizeof (std::uint16_t));
    const auto h = xxh3_128 (buf.data(), buf.size());
    buf.append (reinterpret_cast<const char*> (h.bytes.data()), h.bytes.size());
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    out.write (buf.data(), (std::streamsize) buf.size());
    if (! out)
    {
        if (error) *error = "cannot write " + file.string();
        return false;
    }
    return true;
}

bool VectorStore::load (const std::filesystem::path& file, VectorStore& outStore, std::string* error)
{
    auto fail = [error] (std::string why) { if (error) *error = std::move (why); return false; };
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return fail ("cannot open " + file.string());
    std::string buf ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    if (buf.size() < 4 + 4 + 4 + 8 + 16 || std::memcmp (buf.data(), storeMagic, 4) != 0)
        return fail ("not a vector store file");
    std::uint32_t version = 0, d = 0;
    std::uint64_t n = 0;
    std::memcpy (&version, buf.data() + 4, 4);
    std::memcpy (&d, buf.data() + 8, 4);
    std::memcpy (&n, buf.data() + 12, 8);
    if (version != storeVersion)
        return fail ("unsupported vector store version");
    if (d == 0 || d > 65536 || n > (buf.size() / (sizeof (ItemId) + 2ull * d)))
        return fail ("implausible header");
    const std::size_t payload = 20 + n * sizeof (ItemId) + n * d * sizeof (std::uint16_t);
    if (buf.size() != payload + 16)
        return fail ("truncated or oversized vector store");
    const auto h = xxh3_128 (buf.data(), payload);
    if (std::memcmp (h.bytes.data(), buf.data() + payload, 16) != 0)
        return fail ("checksum mismatch");
    VectorStore s ((int) d);
    s.ids_.resize (n);
    s.data.resize (n * d);
    std::memcpy (s.ids_.data(), buf.data() + 20, n * sizeof (ItemId));
    std::memcpy (s.data.data(), buf.data() + 20 + n * sizeof (ItemId), n * d * sizeof (std::uint16_t));
    outStore = std::move (s);
    return true;
}

// ---- VectorFile ----------------------------------------------------------------------------------

VectorFile::VectorFile (const std::filesystem::path& file, int dimension) : dim (dimension)
{
    std::error_code ec;
    const auto bytes = std::filesystem::file_size (file, ec);
    if (ec || dim <= 0)
        return;
    nrows = (std::size_t) (bytes / (2ull * (std::uint64_t) dim));
#if ! defined(_WIN32)
    fd = ::open (file.c_str(), O_RDONLY);
#else
    // Share delete (and read), not write: the cache manager may delete the file while a reader holds it
    // (the reader keeps the old rows), and nobody may write to it meanwhile. See VectorStore.h.
    const HANDLE h = ::CreateFileW (file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE)
        handle = h;
#endif
}

VectorFile::~VectorFile()
{
#if ! defined(_WIN32)
    if (fd >= 0)
        ::close (fd);
#else
    if (handle != nullptr)
        ::CloseHandle (static_cast<HANDLE> (handle));
#endif
}

void VectorFile::readRows (std::size_t first, std::size_t count, std::uint16_t* out) const
{
    const std::size_t bytes = count * (std::size_t) dim * 2u;
    const std::uint64_t offset = (std::uint64_t) first * (std::uint64_t) dim * 2u;
    char* dst = reinterpret_cast<char*> (out);
    std::size_t done = 0;
#if ! defined(_WIN32)
    while (fd >= 0 && done < bytes)
    {
        const auto got = ::pread (fd, dst + done, bytes - done, (off_t) (offset + done));
        if (got <= 0)
            break;
        done += (std::size_t) got;
    }
#else
    // A positional read: the offset travels in the OVERLAPPED structure, so concurrent readers of one
    // handle do not share a file pointer.
    while (handle != nullptr && done < bytes)
    {
        OVERLAPPED ov {};
        const std::uint64_t at = offset + done;
        ov.Offset = (DWORD) (at & 0xffffffffu);
        ov.OffsetHigh = (DWORD) (at >> 32);
        const DWORD want = (DWORD) (std::min<std::size_t>) (bytes - done, (std::size_t) 1 << 30);
        DWORD got = 0;
        if (! ::ReadFile (static_cast<HANDLE> (handle), dst + done, want, &got, &ov) || got == 0)
            break;
        done += (std::size_t) got;
    }
#endif
    if (done < bytes)
        std::memset (dst + done, 0, bytes - done);
}

void VectorFile::readRow (std::size_t r, std::uint16_t* out) const
{
    readRows (r, 1, out);
}

} // namespace sv::similarity
