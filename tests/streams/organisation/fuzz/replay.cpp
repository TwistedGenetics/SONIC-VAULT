// Runs every file of the given folders through a harness once (Stream B). Built with --coverage and no
// sanitizers by run.sh, to measure the line coverage the kept corpus reaches (gcov).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size);

int main (int argc, char** argv)
{
    std::size_t n = 0;
    for (int i = 1; i < argc; ++i)
        for (auto& e : std::filesystem::directory_iterator (argv[i]))
        {
            if (! e.is_regular_file()) continue;
            std::ifstream in (e.path(), std::ios::binary);
            std::vector<std::uint8_t> d ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            LLVMFuzzerTestOneInput (d.data(), d.size());
            ++n;
        }
    std::printf ("replayed %zu inputs\n", n);
    return 0;
}
