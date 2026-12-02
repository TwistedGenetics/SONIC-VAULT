#pragma once
// Adapter for contract C2 (embedding/1.0) inside sv_similarity.
//
// The lead is moving C2 (ModelId, Embedding, EmbeddingProvider with preprocessingVersion) into a
// header-only `sv_contracts` module with a shared `sv::Result` in sv_core (branch lead/contracts-1).
// Until that lands on develop, sv_similarity codes against this file, which mirrors that shape (same
// type names, members and signatures; written here, not copied from Stream D). Switching is a change
// to this one file: replace the definitions below with `using` aliases of the sv_contracts types.
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace sv::similarity::c2 {

inline constexpr const char* contractVersion = "embedding/1.0";

/** Why an operation failed: a stable code and a readable detail. */
struct Error
{
    std::string code;
    std::string detail;
};

/** A value or an error (stand-in for the shared sv::Result). */
template <typename T>
class Result
{
public:
    Result (T value) : v (std::move (value)) {}
    Result (Error error) : v (std::move (error)) {}
    static Result failure (std::string code, std::string detail) { return Result (Error { std::move (code), std::move (detail) }); }
    bool ok() const { return std::holds_alternative<T> (v); }
    explicit operator bool() const { return ok(); }
    T& value() { return std::get<T> (v); }
    const T& value() const { return std::get<T> (v); }
    const Error& error() const { return std::get<Error> (v); }
private:
    std::variant<T, Error> v;
};

/** Contract C1's PCM description (pcm-access/1.0). */
struct PcmInfo
{
    int channels = 0;
    double sampleRate = 0;
    std::int64_t frames = 0;
    std::string contentHash;            // xxh3-128 of the file, 32 hex digits
};

struct ModelId
{
    std::string name;
    std::string version;
    std::string weightsSha256;          // 64 hex digits
    bool operator== (const ModelId&) const = default;
};

struct Embedding
{
    ModelId model;
    std::vector<float> values;          // L2-normalised
    std::string inputHash;              // "<content hash>/<preprocessing version>"
};

class EmbeddingProvider
{
public:
    virtual ~EmbeddingProvider() = default;
    virtual int dimension() const = 0;
    virtual ModelId model() const = 0;
    virtual std::string preprocessingVersion() const = 0;
    virtual Result<Embedding> embed (const PcmInfo& info, const float* const* channels, std::int64_t frames) = 0;
};

/** "<contentHash>/<preprocessingVersion>". */
inline std::string makeInputHash (std::string_view contentHash, std::string_view preprocessing)
{
    std::string s (contentHash);
    s += '/';
    s += preprocessing;
    return s;
}

/** The preprocessing part of an inputHash (after the last '/'), or empty. */
inline std::string_view preprocessingOf (std::string_view inputHash)
{
    const auto p = inputHash.rfind ('/');
    return p == std::string_view::npos ? std::string_view() : inputHash.substr (p + 1);
}

/** Vectors are compared only with the same ModelId and the same preprocessing (C2). */
inline bool comparable (const Embedding& a, const Embedding& b)
{
    const auto pa = preprocessingOf (a.inputHash);
    return a.model == b.model && ! pa.empty() && pa == preprocessingOf (b.inputHash);
}

} // namespace sv::similarity::c2
