// Writes the clean counterpart of the dense stress set (CleanBreaks.h) for Python, as ../slicefit2/tool.cpp writes the stress set.
//   clean SEED_DENSE TEMPO_OFFSET DIR      C00.f64 (planar) and C00.json ...; stops if the copy of the generator, with the tails off, is not the old one bit for bit
#include "CleanBreaks.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

int main (int argc, char** argv)
{
    if (argc != 4) return 2;
    const auto seed = std::strtoull (argv[1], nullptr, 10);
    const double offset = std::strtod (argv[2], nullptr);
    const auto old = svtest::slicefit::dense (seed, offset), copy = svtest::clean::dense (seed, offset, false), clean = svtest::clean::dense (seed, offset, true);
    std::filesystem::create_directories (argv[3]);
    for (std::size_t i = 0; i < old.size(); ++i)
    {
        if (old[i].pcm != copy[i].pcm || old[i].onsets != copy[i].onsets || old[i].onsets != clean[i].onsets || old[i].pcm[0].size() != clean[i].pcm[0].size() || old[i].pcm == clean[i].pcm) { std::printf ("ERROR: break %zu: the copy is not the old generator\n", i); return 1; }
        char name[32]; std::snprintf (name, sizeof name, "C%02zu", i);
        std::ofstream f (std::filesystem::path (argv[3]) / (std::string (name) + ".f64"), std::ios::binary);
        for (const auto& c : clean[i].pcm) { const std::vector<double> d (c.begin(), c.end()); f.write (reinterpret_cast<const char*> (d.data()), (std::streamsize) (d.size() * sizeof (double))); }
        std::ofstream j (std::filesystem::path (argv[3]) / (std::string (name) + ".json"));
        j << "{\"name\": \"" << clean[i].name << "\", \"rate\": " << clean[i].rate << ", \"channels\": " << clean[i].pcm.size() << ", \"hits\": [";
        for (std::size_t k = 0; k < clean[i].onsets.size(); ++k) j << (k ? ", " : "") << clean[i].onsets[k];
        j << "]}\n";
    }
    return 0;
}
