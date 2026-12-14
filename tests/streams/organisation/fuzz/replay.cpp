// Runs every file of the given folders through a harness once (Stream B). Built with --coverage and no
// sanitizers by run.sh, to measure the line coverage the kept corpus reaches (gcov); also writes a
// harness's seeds (--write-seeds DIR).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size);
extern "C" int SvFuzzWriteSeeds (const char* dir) __attribute__ ((weak));

int main (int argc, char** argv)
{
    // replay --write-seeds DIR: the harness's seed inputs (run.sh clears the gcov counts afterwards).
    if (argc == 3 && std::string (argv[1]) == "--write-seeds")
    {
        if (! SvFuzzWriteSeeds) { std::fprintf (stderr, "this harness has no seeds of its own\n"); return 2; }
        std::filesystem::create_directories (argv[2]);
        std::printf ("wrote %d seeds\n", SvFuzzWriteSeeds (argv[2]));
        return 0;
    }
    std::size_t n = 0;
    for (int i = 1; i < argc; ++i)
    {
        if (! std::filesystem::is_directory (argv[i])) { std::printf ("no folder %s (skipped)\n", argv[i]); continue; }
        for (auto& e : std::filesystem::directory_iterator (argv[i]))
        {
            if (! e.is_regular_file() || e.path().filename().string().rfind ('.', 0) == 0) continue;
            std::ifstream in (e.path(), std::ios::binary);
            std::vector<std::uint8_t> d ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            LLVMFuzzerTestOneInput (d.data(), d.size());
            ++n;
        }
    }
    std::printf ("replayed %zu inputs\n", n);
    return 0;
}
