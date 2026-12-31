#pragma once
// D-73 (SV-ENG-053, ADR-0045): the 72 values of "akai chain: Repitch in front of Revised" (tests/streams/editor/test_akai.cpp), made by the program
// this header is compiled into. r8brain is header code and the linker keeps one copy, so only the app itself, or a program linked as the app is,
// says what the app does. Used by `SonicVault --akai-chain DATAFOLDER` and by the test program sv_akai_app_link. Reads files, writes none.
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/dsp/AkaiStretch.h"
#include "sv/render/Render.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace sv::akaichain {

using Channels = std::vector<std::vector<double>>;

inline std::string textOf (const std::filesystem::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

inline std::string hashOf (const Channels& c)
{
    std::string bytes;
    for (const auto& x : c) for (double v : x)
    {
        std::uint64_t u;
        std::memcpy (&u, &v, 8);
        for (int i = 0; i < 8; ++i) bytes += (char) (u >> (8 * i) & 255);
    }
    return sha256Hex (bytes);
}

struct Sound { std::string name; Channels audio; double ratio; int cycle; };

/** The six sounds: two from files, two of them repeated exactly, noise and pulses in whole numbers. Empty when a file is missing. */
inline std::vector<Sound> sounds (const std::filesystem::path& data)
{
    std::vector<Sound> out;
    for (const auto& [period, ratio] : { std::pair { 100, 1.0375 }, std::pair { 45, 1.618 } })
    {
        const auto bytes = textOf (data / ("akai_near_tie_" + std::to_string (period) + ".f32"));
        if (bytes.size() != (std::size_t) (22050 / period * period) * 4) return {};
        Channels x (1);
        for (std::size_t i = 0; i < bytes.size(); i += 4)
        {
            std::uint32_t u = 0;
            for (std::size_t b = 0; b < 4; ++b) u |= (std::uint32_t) (unsigned char) bytes[i + b] << (8 * b);
            float v;
            std::memcpy (&v, &u, 4);
            x[0].push_back ((double) v);
        }
        out.push_back ({ "near-tie " + std::to_string (period), x, ratio, 2000 });
        for (std::size_t i = (std::size_t) period; i < x[0].size(); ++i) x[0][i] = x[0][i - (std::size_t) period];
        out.push_back ({ "period " + std::to_string (period) + " repeated bit for bit", x, ratio, 2000 });
    }
    Channels noise (2), pulses (2);
    for (int c = 0; c < 2; ++c)
    {
        std::uint64_t x = (std::uint64_t) (101 + c);
        for (int n = 0; n < 20000; ++n)
        {
            x = (1103515245ull * x + 12345ull) % 2147483648ull;
            noise[(std::size_t) c].push_back ((double) std::max<std::int64_t> (-32767, (std::int64_t) (x >> 15) - 32768) / 32768.0);
            pulses[(std::size_t) c].push_back ((double) ((n % 441 < 441 / 4 ? 30000 : -20000) * (c + 1) / 2) / 32768.0);
        }
    }
    out.push_back ({ "noise, stereo", std::move (noise), 1.25, 1000 });
    out.push_back ({ "pulses, stereo", std::move (pulses), 0.8, 1000 });
    return out;
}

/** Compares with akai_chain_linux.json in `data`, prints one line a value; 0 when all 72 are equal. */
inline int run (const std::filesystem::path& data)
{
    const auto parsed = json::parse (textOf (data / "akai_chain_linux.json"));
    const auto all = sounds (data);
    if (! parsed || all.empty()) { std::fprintf (stderr, "akai chain: the recording or a sound is missing\n"); return 2; }
    const auto& recording = *parsed;
    int same = 0, cases = 0;
    for (const auto& sound : all)
        for (const auto& [semitones, cents] : { std::pair { 7, 0.0 }, std::pair { -5, 37.0 }, std::pair { 12, 0.0 }, std::pair { -12, 0.0 } })
        {
            render::SourcePcm pcm;
            pcm.sampleRate = 44100;
            for (const auto& x : sound.audio) pcm.channels.emplace_back (x.begin(), x.end());
            auto r = recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", render::pcmHash (pcm), 44100, (std::int64_t) pcm.channels.size(), pcm.frames() });
            r.pitch.transposeSemitones = semitones; r.pitch.fineCents = cents;
            const auto pitched = render::renderAudio (pcm, r);
            r.time.mode = recipe::TimeMode::ratio; r.time.ratio = sound.ratio; r.time.algorithm = recipe::TimeAlgorithm::akaiRevised;
            r.time.akai = recipe::AkaiParams { sound.cycle, std::nullopt };
            const auto whole = render::renderAudio (pcm, r);
            if (! pitched || ! whole) { std::fprintf (stderr, "akai chain: refused: %s\n", (pitched ? whole : pitched).error().message.c_str()); return 2; }
            dsp::AkaiStretcher s (dsp::AkaiMode::revised, sound.cycle);
            dsp::StretchRequest q;
            q.sampleRate = 44100; q.channels = (int) pcm.channels.size(); q.timeRatio = sound.ratio;
            const auto n = (std::int64_t) std::nearbyint ((double) pitched->frames() * sound.ratio);      // as the test rounds it
            Channels hand (pcm.channels.size(), std::vector<double> ((std::size_t) n));
            std::vector<const double*> from;
            std::vector<double*> to;
            for (const auto& c : pitched->channels) from.push_back (c.data());
            for (auto& c : hand) to.push_back (c.data());
            if (! s.process (q, from.data(), pitched->frames(), to.data(), n, nullptr)) return 2;
            std::string moves;
            for (std::size_t k = 1; k < s.joins().size(); ++k)
                moves += (k > 1 ? " " : "") + std::to_string (s.joins()[k].source - (std::int64_t) std::floor ((double) s.joins()[k].out / sound.ratio));
            const std::string name = sound.name + ", " + std::to_string (semitones) + " semitones " + std::to_string ((int) cents) + " cents: ";
            for (const auto& [what, value] : { std::pair<std::string, std::string> { "after Repitch, SHA-256", hashOf (pitched->channels) }, { "moved by", moves }, { "output SHA-256", hashOf (whole->channels) } })
            {
                const auto& want = recording[name + what];
                const bool match = want.isString() && want.asString() == value;
                ++cases;
                same += match ? 1 : 0;
                std::printf ("%s%s: %s | %s\n", name.c_str(), what.c_str(), value.c_str(), match ? "EQUAL to Linux" : want.isString() ? ("DIFFERS from Linux: " + want.asString()).c_str() : "NO RECORDING");
            }
        }
    std::printf ("akai chain in this program: %d of %d equal to the recording made on Linux\n", same, cases);
    std::fflush (stdout);
    return same == cases && cases == 72 ? 0 : 1;
}

} // namespace sv::akaichain
