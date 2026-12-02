// sv::Result<T> and sv::Error (sv_core): the shared result type of the integration contracts.
#include <catch2/catch_test_macros.hpp>
#include "sv/core/Result.h"
#include <memory>
#include <string>
#include <type_traits>
#include <vector>
#if defined(__unix__) || defined(__APPLE__)
#include <csignal>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
sv::Result<int> half (int x)
{
    if (x % 2 != 0) return sv::Error { "odd_input", std::to_string (x) + " is odd" };
    return x / 2;
}
sv::Result<std::vector<int>> listOf (int n) { return std::vector<int> ((std::size_t) n, 7); }
sv::Result<void> check (bool good) { return good ? sv::Result<void>() : sv::Result<void>::failure ("bad", "not good"); }

struct Pinned   // neither copyable nor movable
{
    explicit Pinned (int v) : value (v) {}
    Pinned (const Pinned&) = delete;
    Pinned& operator= (const Pinned&) = delete;
    int value;
};
} // namespace

TEST_CASE ("Result holds a value or an error with a stable code and a message", "[contracts][result]")
{
    auto a = half (8);
    REQUIRE (a.ok());
    CHECK (static_cast<bool> (a));
    CHECK (a.value() == 4);
    CHECK (*a == 4);

    auto b = half (7);
    REQUIRE_FALSE (b.ok());
    CHECK_FALSE (static_cast<bool> (b));
    CHECK (b.error().code == "odd_input");
    CHECK (b.error().message == "7 is odd");
    CHECK (b.error() == sv::Error { "odd_input", "7 is odd" });

    auto c = sv::Result<std::string>::failure ("not_found", "no such sample");
    REQUIRE_FALSE (c.ok());
    CHECK (c.error().code == "not_found");
    // A string value is not mistaken for an error.
    sv::Result<std::string> d = std::string ("text");
    REQUIRE (d.ok());
    CHECK (d->size() == 4);
}

TEST_CASE ("Result carries move-only values and returns temporaries by value", "[contracts][result]")
{
    sv::Result<std::unique_ptr<int>> p = std::make_unique<int> (42);
    REQUIRE (p.ok());
    CHECK (**p == 42);
    std::unique_ptr<int> owned = std::move (p).value();
    REQUIRE (owned);
    CHECK (*owned == 42);

    // `*f()` on a temporary yields a value, so iterating it does not refer into a destroyed Result.
    static_assert (std::is_same_v<decltype (*listOf (3)), std::vector<int>>);
    static_assert (std::is_same_v<decltype (std::declval<sv::Result<int>&>().value()), int&>);
    static_assert (std::is_same_v<decltype (std::declval<const sv::Result<int>&>().value()), const int&>);
    int sum = 0;
    for (int x : *listOf (3)) sum += x;
    CHECK (sum == 21);

    sv::Result<Pinned> pinned (std::in_place, 5);
    REQUIRE (pinned.ok());
    CHECK (pinned->value == 5);
}

namespace {
struct Base { virtual ~Base() = default; virtual int id() const { return 1; } };
struct Derived final : Base { int id() const override { return 2; } };
sv::Result<std::unique_ptr<Base>> make (bool good)
{
    if (! good) return sv::Error { "refused", "no" };
    return std::make_unique<Derived>();          // unique_ptr<Derived> -> unique_ptr<Base> -> Result
}
sv::Result<std::string> name() { return "kick"; }   // const char* -> std::string -> Result
} // namespace

TEST_CASE ("Result converts a value of another type as std::expected does", "[contracts][result]")
{
    auto m = make (true);
    REQUIRE (m.ok());
    CHECK ((*m)->id() == 2);
    CHECK (make (false).error().code == "refused");
    CHECK (*name() == "kick");
    static_assert (std::is_convertible_v<const char*, sv::Result<std::string>>);
    static_assert (! std::is_convertible_v<int, sv::Result<std::vector<int>>>);        // explicit vector(size_t)
    static_assert (std::is_constructible_v<sv::Result<std::vector<int>>, int>);
    static_assert (std::is_convertible_v<sv::Error, sv::Result<std::string>>);
}

TEST_CASE ("Result<void> is a success by default and an error when given one", "[contracts][result]")
{
    CHECK (check (true).ok());
    CHECK (sv::Result<void>::success().ok());
    const auto r = check (false);
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == "bad");
    CHECK (r.error().message == "not good");
}

TEST_CASE ("Result is nodiscard and never throws", "[contracts][result]")
{
    static_assert (std::is_nothrow_invocable_v<decltype (&sv::Result<int>::ok), const sv::Result<int>&>);
    static_assert (std::is_nothrow_invocable_v<decltype (&sv::Result<void>::ok), const sv::Result<void>&>);
    static_assert (std::is_nothrow_move_constructible_v<sv::Result<int>>);
    static_assert (std::is_nothrow_move_constructible_v<sv::Result<std::string>>);
    SUCCEED();
}

#if defined(__unix__) || defined(__APPLE__)
namespace {
// Runs f in a child process and returns the signal that ended it (0 if it exited normally).
template <typename F> int signalOf (F f)
{
    std::fflush (nullptr);
    const pid_t pid = fork();
    if (pid == 0)
    {
        // The child must not report through Catch2: restore the default abort action (Catch2 installs
        // its own handler, which would print a failure from the child) and silence its output.
        std::signal (SIGABRT, SIG_DFL);
        std::FILE* out = std::freopen ("/dev/null", "w", stdout);
        std::FILE* err = std::freopen ("/dev/null", "w", stderr);
        (void) out; (void) err;
        f();
        _exit (0);
    }
    int status = 0;
    waitpid (pid, &status, 0);
    return WIFSIGNALED (status) ? WTERMSIG (status) : 0;
}
} // namespace

TEST_CASE ("Misusing a Result aborts instead of throwing or returning garbage", "[contracts][result]")
{
    CHECK (signalOf ([] { auto r = half (3); (void) r.value(); }) == SIGABRT);
    CHECK (signalOf ([] { auto r = half (4); (void) r.error(); }) == SIGABRT);
    CHECK (signalOf ([] { auto r = sv::Result<void>(); (void) r.error(); }) == SIGABRT);
    CHECK (signalOf ([] { auto r = half (4); (void) r.value(); }) == 0);   // the control: no abort
}
#endif
