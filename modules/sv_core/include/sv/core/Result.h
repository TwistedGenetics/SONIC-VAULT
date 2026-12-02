#pragma once
// A value or an error: the shared result type for every interface between modules and every
// integration contract (docs/architecture/INTEGRATION-CONTRACTS.md). C++20 has no std::expected.
//
// Guarantees:
// - No exceptions cross a module boundary through this type. Expected failures (a missing file, a
//   damaged backup, an unsupported stage) are returned as an Error with a stable `code` and a precise,
//   human-readable `message`. Nothing in Result throws.
// - Misuse is a programming error, not a failure: value() on an error, or error() on a success, prints
//   the error and the call to stderr and calls std::abort(). It never returns garbage and never throws.
// - A Result holds exactly one of a T or an Error. T must not be a reference or Error itself.
// - `value() &&` and `operator*() &&` return T by value (moved), so `for (auto x : *f())` and
//   `auto& v = *f()` never refer into a destroyed temporary Result.
// - Error codes are lower_snake_case ASCII ("source_changed", "read_range"). Each interface documents
//   the codes it returns; callers branch on `code`, and show `message` to people.
// - Result<void> is the success-or-error form for operations without a value; it is a success when
//   default-constructed.
//
// Header-only; depends only on the standard library.
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace sv {

/** Why an operation failed: a stable code for programs and tests, and a message for people. */
struct Error
{
    std::string code;
    std::string message;
    bool operator== (const Error&) const = default;
};

namespace detail {
[[noreturn]] inline void resultMisuse (const char* what, const Error* error) noexcept
{
    if (error != nullptr)
        std::fprintf (stderr, "sv::Result misuse: %s (error %s: %s)\n", what, error->code.c_str(), error->message.c_str());
    else
        std::fprintf (stderr, "sv::Result misuse: %s\n", what);
    std::fflush (stderr);
    std::abort();
}
} // namespace detail

template <typename T>
class [[nodiscard]] Result
{
    static_assert (! std::is_reference_v<T>, "Result<T&> is not supported; return a pointer or a value");
    static_assert (! std::is_same_v<std::remove_cv_t<T>, Error>, "Result<Error> is ambiguous");

public:
    using value_type = T;

    Result (T value) : v (std::in_place_index<0>, std::move (value)) {}
    Result (Error error) : v (std::in_place_index<1>, std::move (error)) {}
    /** A value converted from another type, as std::expected does: `return std::make_unique<Derived>();`
        into Result<std::unique_ptr<Base>>, or `return "text";` into Result<std::string>. Explicit when
        the conversion to T is. */
    template <typename U>
        requires (std::is_constructible_v<T, U&&> && ! std::is_same_v<std::remove_cvref_t<U>, T>
                  && ! std::is_same_v<std::remove_cvref_t<U>, Result> && ! std::is_same_v<std::remove_cvref_t<U>, Error>
                  && ! std::is_same_v<std::remove_cvref_t<U>, std::in_place_t>)
    explicit (! std::is_convertible_v<U&&, T>) Result (U&& value) : v (std::in_place_index<0>, std::forward<U> (value)) {}
    /** A value constructed in place (for types that are not movable, or to avoid a move). */
    template <typename... Args>
    explicit Result (std::in_place_t, Args&&... args) : v (std::in_place_index<0>, std::forward<Args> (args)...) {}

    static Result failure (std::string code, std::string message) { return Result (Error { std::move (code), std::move (message) }); }

    bool ok() const noexcept { return v.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    /** Precondition: ok(). Otherwise aborts (see the guarantees above). */
    T& value() & { check(); return *std::get_if<0> (&v); }
    const T& value() const& { check(); return *std::get_if<0> (&v); }
    T value() && { check(); return std::move (*std::get_if<0> (&v)); }

    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }
    T operator*() && { return std::move (*this).value(); }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }

    /** Precondition: ! ok(). Otherwise aborts. */
    const Error& error() const
    {
        if (ok()) detail::resultMisuse ("error() called on a success", nullptr);
        return *std::get_if<1> (&v);
    }

private:
    void check() const
    {
        if (! ok()) detail::resultMisuse ("value() called on an error", std::get_if<1> (&v));
    }
    std::variant<T, Error> v;
};

template <>
class [[nodiscard]] Result<void>
{
public:
    using value_type = void;

    Result() = default;
    Result (Error error) : e (std::move (error)) {}

    static Result success() { return {}; }
    static Result failure (std::string code, std::string message) { return Result (Error { std::move (code), std::move (message) }); }

    bool ok() const noexcept { return ! e.has_value(); }
    explicit operator bool() const noexcept { return ok(); }

    /** Precondition: ! ok(). Otherwise aborts. */
    const Error& error() const
    {
        if (ok()) detail::resultMisuse ("error() called on a success", nullptr);
        return *e;
    }

private:
    std::optional<Error> e;
};

} // namespace sv
