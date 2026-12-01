#pragma once
// Result type for the organisation model (Stream B). An operation either succeeds with a value or
// returns an Error with a code and a message written for the person using the app. Nothing here
// throws for expected refusals (a cycle, a damaged backup); exceptions are kept for programming
// errors and database failures, which are turned into ErrorCode::database at the module boundary.
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace sv::virt {

enum class ErrorCode
{
    notFound,          // no such node, item, icon or saved search
    invalidArgument,   // empty name, bad colour, bad position
    notAllowed,        // the kind rules refuse it (items in a group, a group inside a folder, ...)
    cycle,             // a node moved into itself or its own descendant
    depthLimit,        // nesting deeper than maxDepth
    conflict,          // undo/redo refused: the rows changed since (nothing is applied)
    nothingToUndo,
    schemaUnsupported, // needs the proposed organisation migration (collections, saved-search order, pending items)
    io,                // reading or writing a file failed
    damaged,           // a backup or PNG that fails its checks
    newerVersion,      // a backup or stored query from a newer format version
    unsupported,       // a valid file this version does not handle (interlaced PNG)
    tooLarge,
    tooSmall,
    notPng,
    unresolved,        // restore refused because references could not be matched and were not accepted
    database,          // SQLite reported an error
};

std::string_view errorCodeName (ErrorCode c);

struct Error
{
    ErrorCode code = ErrorCode::invalidArgument;
    std::string message;
};

inline Error fail (ErrorCode c, std::string message) { return Error { c, std::move (message) }; }

template <typename T>
class [[nodiscard]] Result
{
public:
    Result (T value) : v (std::in_place_index<0>, std::move (value)) {}
    Result (Error e) : v (std::in_place_index<1>, std::move (e)) {}

    bool ok() const { return v.index() == 0; }
    explicit operator bool() const { return ok(); }
    const T& value() const& { check(); return std::get<0> (v); }
    T& value() & { check(); return std::get<0> (v); }
    // On a temporary the value is returned by value, so `for (auto x : *store.children (p))` and
    // `auto& x = *f()` do not refer into a destroyed Result.
    T value() && { check(); return std::get<0> (std::move (v)); }
    T value() const&& { check(); return std::get<0> (v); }
    const T& operator*() const& { return value(); }
    T& operator*() & { return value(); }
    T operator*() && { return std::move (*this).value(); }
    T operator*() const&& { return std::move (*this).value(); }
    const T* operator->() const { return &value(); }
    T* operator->() { return &value(); }
    const Error& error() const
    {
        if (ok()) throw std::logic_error ("Result::error() called on a success");
        return std::get<1> (v);
    }

private:
    void check() const
    {
        if (! ok()) throw std::logic_error ("Result::value() called on an error: " + std::get<1> (v).message);
    }
    std::variant<T, Error> v;
};

template <>
class [[nodiscard]] Result<void>
{
public:
    Result() = default;
    Result (Error error) : e (std::move (error)) {}
    bool ok() const { return ! e.has_value(); }
    explicit operator bool() const { return ok(); }
    const Error& error() const
    {
        if (ok()) throw std::logic_error ("Result::error() called on a success");
        return *e;
    }

private:
    std::optional<Error> e;
};

} // namespace sv::virt
