#pragma once
// Rule 1 in every export test (D-52: "verify source files remain unchanged"): a fixture that holds a library of
// source files hashes every file when it is built and again when it is destroyed, and the test fails if anything
// was added, removed or changed. A test that changes its sources on purpose (to show that a changed source is
// caught) says so with accept().
#include "ExportTestSupport.h"

#include <catch2/catch_test_macros.hpp>
#include <exception>

namespace svtest::exp {

class SourceGuard
{
public:
    explicit SourceGuard (fs::path root) : root_ (std::move (root)), before_ (snapshot (root_)) {}
    SourceGuard (const SourceGuard&) = delete;
    SourceGuard& operator= (const SourceGuard&) = delete;
    /** The test itself changed the sources, as a person might: they are the new reference. */
    void accept() { before_ = snapshot (root_); }
    std::size_t files() const { return before_.size(); }
    ~SourceGuard()
    {
        if (std::uncaught_exceptions() != 0) return;   // a failed REQUIRE is already the test's failure
        INFO ("source files under " << sv::pathToUtf8 (root_) << " (rule 1: only read, never changed)");
        CHECK (snapshot (root_) == before_);
    }
private:
    fs::path root_;
    std::map<std::string, std::string> before_;
};

} // namespace svtest::exp
