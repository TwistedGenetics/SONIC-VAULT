#pragma once
// Runs a program (the independent Python readers) with exact arguments, without a shell. std::system passes
// the line to cmd.exe on Windows, which strips the first and last quote of a line that starts with one
// ("The filename, directory name, or volume label syntax is incorrect"); on POSIX it goes through /bin/sh.
// Here: POSIX posix_spawn with the arguments as given; Windows _wspawnv, with each argument quoted by the
// Microsoft C runtime / CommandLineToArgvW rules (windowsQuote, pure and tested on every platform).
#include "sv/core/Util.h"

#include <cerrno>
#include <cstdio>
#include <string>
#include <vector>

#if defined(_WIN32)
  #include <process.h>
#else
  #include <spawn.h>
  #include <sys/wait.h>
extern char** environ;
#endif

namespace svtest::exp {

/** One argument for a Windows command line: in double quotes; a double quote is escaped with a backslash,
 *  and the backslashes before it, or before the closing quote, are doubled; other backslashes are literal. */
inline std::string windowsQuote (const std::string& arg)
{
    std::string q = "\"";
    std::size_t backslashes = 0;
    for (char c : arg)
    {
        if (c == '\\') { ++backslashes; continue; }
        if (c == '"') { q.append (backslashes * 2 + 1, '\\'); q += '"'; }
        else { q.append (backslashes, '\\'); q += c; }
        backslashes = 0;
    }
    q.append (backslashes * 2, '\\');
    q += '"';
    return q;
}

/** Returned when the program could not be started (the reason is printed). Never 0. */
inline constexpr int runFailed = -1000;

/** Runs args[0] (a full path) with args[1..]; returns its exit status, or runFailed. */
inline int runProgram (const std::vector<std::string>& args)
{
    if (args.empty()) return runFailed;
#if defined(_WIN32)
    std::vector<std::wstring> quoted;
    for (const auto& a : args) quoted.push_back (sv::utf8ToPath (windowsQuote (a)).wstring());
    std::vector<const wchar_t*> argv;
    for (const auto& q : quoted) argv.push_back (q.c_str());
    argv.push_back (nullptr);
    const auto exe = sv::utf8ToPath (args[0]).make_preferred().wstring();
    const auto rc = _wspawnv (_P_WAIT, exe.c_str(), argv.data());
    if (rc == -1)
    {
        std::fprintf (stderr, "runProgram: cannot start %s (errno %d)\n", args[0].c_str(), errno);
        return runFailed;
    }
    return (int) rc;
#else
    std::vector<std::string> copies (args);
    std::vector<char*> argv;
    for (auto& a : copies) argv.push_back (a.data());
    argv.push_back (nullptr);
    pid_t pid = 0;
    if (const int e = posix_spawn (&pid, copies[0].c_str(), nullptr, nullptr, argv.data(), environ); e != 0)
    {
        std::fprintf (stderr, "runProgram: cannot start %s (error %d)\n", args[0].c_str(), e);
        return runFailed;
    }
    int status = 0;
    while (waitpid (pid, &status, 0) < 0)
        if (errno != EINTR) return runFailed;
    return WIFEXITED (status) ? WEXITSTATUS (status) : runFailed;
#endif
}

/** The configured Python (SV_PYTHON3), or empty when none was found at configure time. */
inline std::string configuredPython()
{
#ifdef SV_PYTHON3
    return SV_PYTHON3;
#else
    return {};
#endif
}

} // namespace svtest::exp
