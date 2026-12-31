#pragma once
// Break workflow tests: made-up breaks, and the Python references (standard library only).
#include "ExportTestSupport.h"
#include "sv/breaks/Tempo.h"
#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <random>

namespace svtest::breaks_ {

namespace fs = std::filesystem;
namespace br = sv::breaks;

inline fs::path here() { return svtest::sourceDir() / "tests" / "streams" / "breaks"; }

/** Runs one of this folder's Python programs: its exit code, or nullopt without an interpreter. */
inline std::optional<int> python (const std::string& script, const std::vector<std::string>& args)
{
    const std::string exe = SV_PYTHON3;
    if (exe.empty()) return std::nullopt;
    std::vector<std::string> all { exe, "-I", sv::pathToUtf8 (here() / script) };
    all.insert (all.end(), args.begin(), args.end());
    return svtest::exp::runProgram (all);
}

inline std::int64_t between (std::mt19937_64& r, std::int64_t lo, std::int64_t hi)
{
    return lo + (std::int64_t) (r() % (std::uint64_t) (hi - lo + 1));
}

inline constexpr int rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };

/** A region of about `bpm` with `bars` bars that starts somewhere in a longer source. */
inline br::SourceRegion regionOf (int rate, int bars, double bpm, std::int64_t start)
{
    const auto n = (std::int64_t) std::llround (240.0 * bars * rate / bpm);
    return { start, start + n, start + n + 1000, rate };
}

} // namespace svtest::breaks_
