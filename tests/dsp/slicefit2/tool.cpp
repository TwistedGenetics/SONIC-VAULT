// For criterion B5 of tg.slicefit/2 (RULES.md): runs the product on breaks that Python made, and writes the breaks of the old generators for Python. Evaluation only, never in the app; built by hand (build.sh).
//   tool render JOBS             one job a line: VERSION TAIL RATIO RATE CHANNELS FRAMES IN OUT START,START,...    IN and OUT: planar little-endian float64
//   tool stress SEED_DENSE SEED_SEPARATED TEMPO_OFFSET DIR     HeldOutBreaks.h and BreakGenerator.h, unchanged: NAME.f64 (planar) and NAME.json
#include "../slicefit/HeldOutBreaks.h"
#include "sv/dsp/SliceFit.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
void write (const std::filesystem::path& p, const std::vector<std::vector<double>>& channels)
{
    std::ofstream f (p, std::ios::binary);
    for (const auto& c : channels) f.write (reinterpret_cast<const char*> (c.data()), (std::streamsize) (c.size() * sizeof (double)));
}

int render (const char* jobs)
{
    std::ifstream list (jobs);
    std::string line;
    int done = 0;
    while (std::getline (list, line))
    {
        std::istringstream s (line);
        int version = 0, channels = 0; std::string tail, in, out, starts, ratio;
        sv::dsp::SliceFitRequest q;
        if (! (s >> version >> tail >> ratio >> q.sampleRate >> channels >> q.frames >> in >> out >> starts)) { std::printf ("ERROR job: %s\n", line.c_str()); return 1; }
        q.ratio = std::strtod (ratio.c_str(), nullptr);
        q.tail = tail == "repeat" ? sv::dsp::SliceTail::repeat : sv::dsp::SliceTail::gap;
#ifdef SV_SLICEFIT_VERSIONS
        q.version = version;
#else
        if (version != 1) { std::puts ("ERROR this build has version 1 only"); return 1; }
#endif
        for (std::istringstream p (starts); std::getline (p, line, ',');) q.starts.push_back (std::strtoll (line.c_str(), nullptr, 10));
        std::vector<std::vector<double>> audio ((std::size_t) channels, std::vector<double> ((std::size_t) q.frames)), result;
        std::ifstream f (in, std::ios::binary);
        for (auto& c : audio) f.read (reinterpret_cast<char*> (c.data()), (std::streamsize) (c.size() * sizeof (double)));
        if (! f) { std::printf ("ERROR cannot read %s\n", in.c_str()); return 1; }
        if (const auto ok = sv::dsp::applySliceFit (q, audio, result); ! ok) { std::printf ("ERROR %s: %s\n", in.c_str(), ok.error().message.c_str()); return 1; }
        write (out, result);
        ++done;
    }
    std::printf ("%d renders\n", done);
    return done > 0 ? 0 : 1;
}

int stress (char** a)
{
    const std::filesystem::path dir (a[3]);
    std::filesystem::create_directories (dir);
    for (int which = 0; which < 2; ++which)
    {
        const auto seed = std::strtoull (a[which], nullptr, 10);
        const auto set = which == 0 ? svtest::slicefit::dense (seed, std::strtod (a[2], nullptr)) : svtest::slicefit::separated (seed, std::strtod (a[2], nullptr));
        for (std::size_t i = 0; i < set.size(); ++i)
        {
            const auto& b = set[i];
            char name[32]; std::snprintf (name, sizeof name, "%c%02zu", which == 0 ? 'D' : 'S', i);
            std::vector<std::vector<double>> x;
            for (const auto& c : b.pcm) x.emplace_back (c.begin(), c.end());
            write (dir / (std::string (name) + ".f64"), x);
            std::ofstream j (dir / (std::string (name) + ".json"));
            j << "{\"name\": \"" << b.name << "\", \"rate\": " << b.rate << ", \"channels\": " << b.pcm.size() << ", \"hits\": [";
            for (std::size_t k = 0; k < b.onsets.size(); ++k) j << (k ? ", " : "") << b.onsets[k];
            j << "]}\n";
        }
    }
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc == 3 && std::string (argv[1]) == "render") return render (argv[2]);
    if (argc == 6 && std::string (argv[1]) == "stress") return stress (argv + 2);
    std::puts ("usage: see the head of tool.cpp");
    return 2;
}
