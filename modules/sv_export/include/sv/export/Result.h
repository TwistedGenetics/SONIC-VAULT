#pragma once
// Error and result types for sv_export. The integration contracts use Result<T>, but sv_core has no shared
// type yet; this local one is replaced by the lead's when it exists (architecture §13, question 6).
#include <string>
#include <utility>
#include <variant>

namespace sv::exp {

enum class Errc
{
    ok,
    invalidTemplate,          // template grammar or unknown token/filter
    missingValue,             // strict templates: a token had no value
    nameCollision,            // collision policy "fail"
    pathTooLong,              // relative path over the target's limit
    invalidPlan,              // plan has errors; nothing is written
    destinationInsideLibrary, // the export would be written inside a registered library
    libraryInsideDestination, // a registered library lies inside the export target
    destinationExists,        // target exists and no (valid) replace confirmation was given
    confirmationStale,        // the target changed since the user confirmed replacing it
    destinationMissing,       // parent folder does not exist
    notEnoughSpace,           // pre-flight free-space check
    permissionDenied,
    diskFull,
    ioError,
    sourceMissing,            // source offline or unreadable
    sourceChanged,            // source content hash differs from the plan's pinned hash
    renderFailed,
    renderUnavailable,        // render path not provided (prototype: C4 not integrated)
    cancelled,
    zipLimit,                 // over the limits of ZIP without ZIP64
    invalidProfile,
    notFound,
};

const char* errcName (Errc);

struct Error
{
    Errc code = Errc::ok;
    std::string detail;
};

/** Success or an error, for operations without a value. */
struct Status
{
    Errc code = Errc::ok;
    std::string detail;
    bool ok() const { return code == Errc::ok; }
    static Status success() { return {}; }
    static Status failure (Errc c, std::string d) { return { c, std::move (d) }; }
};

template <class T>
class Result
{
public:
    Result (T v) : v_ (std::move (v)) {}
    Result (Error e) : v_ (std::move (e)) {}
    Result (Status s) : v_ (Error { s.code, std::move (s.detail) }) {}
    bool ok() const { return v_.index() == 0; }
    explicit operator bool() const { return ok(); }
    T& value() { return std::get<0> (v_); }
    const T& value() const { return std::get<0> (v_); }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }
    T& operator*() { return value(); }
    const T& operator*() const { return value(); }
    const Error& error() const { return std::get<1> (v_); }
    Status status() const { return ok() ? Status {} : Status { error().code, error().detail }; }
private:
    std::variant<T, Error> v_;
};

} // namespace sv::exp
