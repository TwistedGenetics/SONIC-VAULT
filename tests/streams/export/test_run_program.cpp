// runProgram (RunProgram.h): the tests start Python without a shell, so arguments reach it exactly on every
// platform (Windows CI failed with cmd.exe's "The filename, directory name, or volume label syntax is
// incorrect" when std::system was used). windowsQuote is checked against the Microsoft C runtime /
// CommandLineToArgvW rules here on every platform; the round trip runs the real start on each platform.
#include "ExportTestSupport.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

TEST_CASE ("windowsQuote follows the Microsoft C runtime quoting rules", "[export][run]")
{
    // Expected strings from the documented rules: inside quotes, 2n backslashes before a quote give n
    // backslashes and end the quote; 2n+1 give n backslashes and a literal quote; others are literal.
    CHECK (windowsQuote ("abc") == "\"abc\"");
    CHECK (windowsQuote ("") == "\"\"");
    CHECK (windowsQuote ("a b") == "\"a b\"");
    CHECK (windowsQuote ("a\"b") == "\"a\\\"b\"");                         // a"b      -> "a\"b"
    CHECK (windowsQuote ("a\\b") == "\"a\\b\"");                           // a\b      -> "a\b"
    CHECK (windowsQuote ("a\\") == "\"a\\\\\"");                           // a\       -> "a\\"
    CHECK (windowsQuote ("a\\\"b") == "\"a\\\\\\\"b\"");                   // a\"b     -> "a\\\"b"
    CHECK (windowsQuote ("C:\\Program Files\\x\\") == "\"C:\\Program Files\\x\\\\\"");
    CHECK (windowsQuote ("C:\\Users\\RUNNER~1\\AppData") == "\"C:\\Users\\RUNNER~1\\AppData\"");
}

TEST_CASE ("runProgram passes arguments exactly, with no shell", "[export][run]")
{
    const std::string python = configuredPython();
    if (python.empty()) SKIP ("python3 was not found when configuring; nothing to start");
    svtest::TempDir tmp;
    const auto out = tmp.path / "argv.json";
    const std::vector<std::string> args { "plain", "with space", "quote\"inside", "back\\slash", "trailing\\", "both\\\"", "",
                                          "caf\xC3\xA9 \xE2\x80\x93 ok", "percent %PATH% & | < > ^ $HOME `x` ;", "--looks-like-an-option" };
    std::vector<std::string> argv { python, "-I", "-c",
                                    "import json, sys; open(sys.argv[1], 'w', encoding='utf-8').write(json.dumps(sys.argv[2:]))",
                                    sv::pathToUtf8 (out) };
    argv.insert (argv.end(), args.begin(), args.end());
    const int rc = runProgram (argv);
    REQUIRE (rc == 0);   // a configured Python that cannot be started is a failure, never a skip
    auto got = sv::json::parse (readBytes (out));
    REQUIRE (got.has_value());
    REQUIRE (got->items().size() == args.size());
    for (std::size_t i = 0; i < args.size(); ++i) CHECK (got->items()[i].asString() == args[i]);

    // The exit status comes back; a program that cannot be started is reported as runFailed.
    CHECK (runProgram ({ python, "-I", "-c", "import sys; sys.exit(3)" }) == 3);
    CHECK (runProgram ({ sv::pathToUtf8 (tmp.path / "no-such-program") }) == runFailed);
}
