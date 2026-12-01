#pragma once
// A value or an error, for the sv_ml interfaces (contract C2, embedding/1.0).
//
// The integration contracts write `Result<T>`, but no shared result type exists yet in sv_core (C++20 has
// no std::expected). This one lives in sv_ml until the lead adds a shared `sv::Result` to sv_core; sv_ml
// will then alias it. Stream D, phase-4/ai-dsp.
#include <string>
#include <utility>
#include <variant>

namespace sv::ml {

/** Why an operation failed: a stable code (for tests and logs) and a human-readable detail. */
struct Error
{
    std::string code;
    std::string detail;
};

template <typename T>
class Result
{
public:
    Result (T value) : v (std::move (value)) {}
    Result (Error error) : v (std::move (error)) {}
    static Result failure (std::string code, std::string detail) { return Result (Error { std::move (code), std::move (detail) }); }

    bool ok() const { return std::holds_alternative<T> (v); }
    explicit operator bool() const { return ok(); }

    /** Precondition: ok(). */
    T& value() { return std::get<T> (v); }
    const T& value() const { return std::get<T> (v); }
    /** Precondition: ! ok(). */
    const Error& error() const { return std::get<Error> (v); }

private:
    std::variant<T, Error> v;
};

} // namespace sv::ml
