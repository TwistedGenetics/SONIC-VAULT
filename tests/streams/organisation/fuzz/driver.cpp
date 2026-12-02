// In-house coverage-guided fuzzing driver (Stream B). Used where no libFuzzer runtime exists (this sandbox's
// clang ships no compiler-rt): the code under test is compiled by GCC with -fsanitize-coverage=trace-pc
// (and ASan/UBSan), and this file, compiled WITHOUT it, supplies __sanitizer_cov_trace_pc, which records
// edges (previous and current block, hashed into 64 Ki counters, AFL-style hit-count buckets). An input
// that reaches a new edge or bucket joins the corpus and is written to the output folder. Mutations: bit
// and byte changes, interesting values, inserts, deletes, copies inside the input and splices with other
// corpus entries, the harness's LLVMFuzzerCustomMutator when it has one (half the time), and the
// harness's SvFuzzFixup (half the time). On a sanitizer report or an abort the input is written as
// crash-<hash> before the process ends. Not a replacement for libFuzzer's engine; the same harnesses run
// under libFuzzer in CI (SV_ORG_LIBFUZZER).
//
// Usage: driver SECONDS SEED OUTDIR SEEDDIR...      driver --write-seeds DIR
#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>
#include <sanitizer/common_interface_defs.h>

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size);
extern "C" std::size_t LLVMFuzzerCustomMutator (std::uint8_t* data, std::size_t size, std::size_t maxSize, unsigned int seed) __attribute__ ((weak));
extern "C" void SvFuzzFixup (std::vector<std::uint8_t>& data) __attribute__ ((weak));
extern "C" int SvFuzzWriteSeeds (const char* dir) __attribute__ ((weak));

namespace fs = std::filesystem;

namespace {
constexpr std::size_t mapSize = 1u << 16;
std::uint8_t hits[mapSize];
std::uint8_t seen[mapSize];          // OR of the buckets ever reached, per edge
std::uintptr_t previous = 0;
bool recording = false;

std::vector<std::uint8_t> currentInput;
fs::path outDir;

std::uint64_t fnv (const std::vector<std::uint8_t>& d)
{
    std::uint64_t h = 1469598103934665603ull;
    for (auto b : d) { h ^= b; h *= 1099511628211ull; }
    return h;
}
std::string hexName (const std::vector<std::uint8_t>& d)
{
    char b[32];
    std::snprintf (b, sizeof b, "%016llx", (unsigned long long) fnv (d));
    return b;
}

void writeCrash()
{
    if (outDir.empty()) return;
    const auto file = outDir / ("crash-" + hexName (currentInput));
    if (FILE* f = std::fopen (file.c_str(), "wb")) { std::fwrite (currentInput.data(), 1, currentInput.size(), f); std::fclose (f); }
    std::fprintf (stderr, "driver: the input that failed is %s\n", file.c_str());
}
void onSignal (int sig) { writeCrash(); std::signal (sig, SIG_DFL); std::raise (sig); }

std::uint8_t bucket (std::uint8_t n)
{
    if (n == 0) return 0;
    if (n == 1) return 1;
    if (n == 2) return 2;
    if (n == 3) return 4;
    if (n < 8) return 8;
    if (n < 16) return 16;
    if (n < 32) return 32;
    if (n < 128) return 64;
    return 128;
}

// Runs one input; true when it reached something new.
bool run (const std::vector<std::uint8_t>& input)
{
    currentInput = input;
    std::memset (hits, 0, sizeof hits);
    previous = 0;
    recording = true;
    LLVMFuzzerTestOneInput (input.data(), input.size());
    recording = false;
    bool fresh = false;
    for (std::size_t i = 0; i < mapSize; ++i)
    {
        if (hits[i] == 0) continue;
        const auto b = bucket (hits[i]);
        if ((seen[i] & b) == 0) { seen[i] |= b; fresh = true; }
    }
    return fresh;
}

std::size_t edgesSeen() { return (std::size_t) std::count_if (std::begin (seen), std::end (seen), [] (std::uint8_t s) { return s != 0; }); }

std::vector<std::uint8_t> readFile (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return std::vector<std::uint8_t> ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
}
} // namespace

extern "C" void __sanitizer_cov_trace_pc()
{
    if (! recording) return;
    const auto pc = (std::uintptr_t) __builtin_return_address (0);
    const std::uintptr_t here = (pc ^ (pc >> 15)) & (mapSize - 1);
    auto& h = hits[(here ^ previous) & (mapSize - 1)];
    if (h != 255) ++h;
    previous = here >> 1;
}

int main (int argc, char** argv)
{
    if (argc == 3 && std::string (argv[1]) == "--write-seeds")
    {
        if (! SvFuzzWriteSeeds) { std::fprintf (stderr, "this harness has no seed writer\n"); return 2; }
        fs::create_directories (argv[2]);
        std::printf ("wrote %d seeds\n", SvFuzzWriteSeeds (argv[2]));
        return 0;
    }
    if (argc < 5) { std::fprintf (stderr, "usage: driver SECONDS SEED OUTDIR SEEDDIR... | driver --write-seeds DIR\n"); return 2; }
    const double seconds = std::atof (argv[1]);
    std::mt19937 g ((unsigned) std::strtoul (argv[2], nullptr, 10));
    outDir = argv[3];
    fs::create_directories (outDir);
    __sanitizer_set_death_callback (writeCrash);
    for (int s : { SIGABRT, SIGSEGV, SIGBUS, SIGFPE, SIGILL }) std::signal (s, onSignal);

    std::vector<std::vector<std::uint8_t>> corpus;
    std::set<std::uint64_t> known;
    auto add = [&] (const std::vector<std::uint8_t>& d, bool write)
    {
        if (! known.insert (fnv (d)).second) return;
        corpus.push_back (d);
        if (write) { std::ofstream (outDir / hexName (d), std::ios::binary).write ((const char*) d.data(), (std::streamsize) d.size()); }
    };
    for (int i = 4; i < argc; ++i)
        if (fs::is_directory (argv[i]))
            for (auto& e : fs::directory_iterator (argv[i]))
                if (e.is_regular_file() && e.path().filename().string().rfind ("crash-", 0) != 0)
                {
                    auto d = readFile (e.path());
                    run (d);
                    add (d, false);
                }
    if (corpus.empty()) corpus.push_back ({});
    std::printf ("driver: %zu seeds, %zu edges\n", corpus.size(), edgesSeen());

    static const std::uint32_t interesting[] = { 0, 1, 2, 3, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255, 256, 1023, 1024, 4095, 4096, 32767, 32768, 65535, 65536,
                                                 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF };
    const std::size_t maxLen = 256 * 1024;
    const auto start = std::chrono::steady_clock::now();
    auto lastReport = start;
    std::uint64_t execs = 0;
    while (true)
    {
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double> (now - start).count();
        if (elapsed >= seconds) break;
        if (std::chrono::duration<double> (now - lastReport).count() >= 30)
        {
            std::printf ("driver: %.0f s, %llu runs, corpus %zu, edges %zu\n", elapsed, (unsigned long long) execs, corpus.size(), edgesSeen());
            std::fflush (stdout);
            lastReport = now;
        }
        auto d = corpus[g() % corpus.size()];
        if (LLVMFuzzerCustomMutator && g() % 2 == 0)
        {
            const auto used = d.size();
            d.resize (maxLen);
            const auto n = LLVMFuzzerCustomMutator (d.data(), used, maxLen, (unsigned) g());
            if (n == 0) continue;
            d.resize (n);
        }
        else
        {
            const int rounds = 1 + (int) (g() % 4);
            for (int r = 0; r < rounds; ++r)
            {
                const auto pos = d.empty() ? 0 : (std::size_t) (g() % d.size());
                switch (g() % 9)
                {
                    case 0: if (! d.empty()) d[pos] ^= (std::uint8_t) (1u << (g() % 8)); break;
                    case 1: if (! d.empty()) d[pos] = (std::uint8_t) g(); break;
                    case 2:
                    {
                        const auto v = interesting[g() % (sizeof interesting / sizeof interesting[0])];
                        const int width = 1 << (g() % 3);          // 1, 2 or 4 bytes, big-endian
                        for (int k = 0; k < width && pos + (std::size_t) k < d.size(); ++k) d[pos + (std::size_t) k] = (std::uint8_t) (v >> (8 * (width - 1 - k)));
                        break;
                    }
                    case 3: if (d.size() < maxLen) d.insert (d.begin() + (std::ptrdiff_t) pos, 1 + g() % 16, (std::uint8_t) g()); break;
                    case 4: if (! d.empty()) d.erase (d.begin() + (std::ptrdiff_t) pos, d.begin() + (std::ptrdiff_t) std::min (d.size(), pos + 1 + g() % 64)); break;
                    case 5: if (! d.empty()) { const auto from = g() % d.size(); const auto len = std::min<std::size_t> (1 + g() % 64, d.size() - from);
                                                std::vector<std::uint8_t> chunk (d.begin() + (std::ptrdiff_t) from, d.begin() + (std::ptrdiff_t) (from + len));
                                                if (d.size() + len <= maxLen) d.insert (d.begin() + (std::ptrdiff_t) pos, chunk.begin(), chunk.end()); } break;
                    case 6: { const auto& other = corpus[g() % corpus.size()]; if (! other.empty() && ! d.empty())
                              { const auto cut = g() % other.size(); d.resize (pos); d.insert (d.end(), other.begin() + (std::ptrdiff_t) cut, other.end()); } } break;
                    case 7: if (! d.empty()) d.resize (g() % d.size()); break;
                    default: if (! d.empty()) d[pos] = (std::uint8_t) (d[pos] + 1 + g() % 3); break;
                }
            }
        }
        if (SvFuzzFixup && g() % 2 == 0) SvFuzzFixup (d);
        if (d.size() > maxLen) d.resize (maxLen);
        ++execs;
        if (run (d)) add (d, true);
    }
    std::printf ("driver: done after %.1f s: %llu runs, corpus %zu, edges %zu, no failure\n",
                 std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(), (unsigned long long) execs, corpus.size(), edgesSeen());
    return 0;
}
