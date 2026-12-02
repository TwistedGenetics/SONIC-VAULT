#pragma once
// Shared helpers for Stream E's C++ tests: fixture loading and the analytic parity signals that
// prototypes/similarity/make_cpp_fixtures.py also generates (synth() there mirrors synth() here).
#include "sv/core/Json.h"
#include "sv/similarity/Fingerprint.h"   // resamplePoly
#include "sv/similarity/VectorIndex.h"   // SplitMix64

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace svtest {

/** A temporary directory of its own for one test: unique name (random, so tests running in parallel under
    ctest -j never share a file), removed with everything in it when the object goes. Declare it first in
    a test, so it is destroyed last, after every reader that holds one of its files has been closed
    (Windows cannot delete a file another handle holds without share-delete). */
class TempDir
{
public:
    TempDir()
    {
        std::random_device rd;
        std::mt19937_64 g (((std::uint64_t) rd() << 32) ^ (std::uint64_t) rd()
                           ^ (std::uint64_t) std::chrono::steady_clock::now().time_since_epoch().count());
        for (int attempt = 0; attempt < 100; ++attempt)
        {
            char name[48];
            std::snprintf (name, sizeof name, "sv-similarity-%016llx", (unsigned long long) g());
            const auto candidate = std::filesystem::temp_directory_path() / name;
            std::error_code ec;
            if (std::filesystem::create_directory (candidate, ec) && ! ec)
            {
                dir = candidate;
                return;
            }
        }
        throw std::runtime_error ("cannot create a unique temporary directory");
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all (dir, ec);
        if (ec)
            std::fprintf (stderr, "warning: could not remove %s: %s\n", dir.string().c_str(), ec.message().c_str());
    }
    TempDir (const TempDir&) = delete;
    TempDir& operator= (const TempDir&) = delete;
    std::filesystem::path path (const std::string& name) const { return dir / name; }
private:
    std::filesystem::path dir;
};

inline sv::json::Value loadFixture (const std::string& name)
{
    const std::string path = std::string (SV_SOURCE_DIR) + "/tests/streams/similarity/fixtures/" + name;
    std::ifstream in (path, std::ios::binary);
    if (! in)
        throw std::runtime_error ("missing fixture " + path + " (run prototypes/similarity/make_cpp_fixtures.py)");
    std::stringstream ss;
    ss << in.rdbuf();
    auto v = sv::json::parse (ss.str());
    if (! v)
        throw std::runtime_error ("fixture is not JSON: " + path);
    return *v;
}

/** Bit i of a little-endian packed hex string. */
inline std::vector<std::uint8_t> unpackHexBits (const std::string& hex, std::size_t nbits)
{
    std::vector<std::uint8_t> bits (nbits, 0);
    auto nib = [] (char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (std::size_t i = 0; i < nbits; ++i)
    {
        const std::size_t byte = i / 8;
        const int b = (nib (hex[2 * byte]) << 4) | nib (hex[2 * byte + 1]);
        bits[i] = (std::uint8_t) ((b >> (i % 8)) & 1);
    }
    return bits;
}

inline std::vector<double> noise (std::uint64_t seed, std::size_t n)
{
    sv::similarity::SplitMix64 g (seed);
    std::vector<double> v (n);
    for (auto& x : v)
        x = 2.0 * ((double) (g.next() >> 11) * (1.0 / 9007199254740992.0)) - 1.0;
    return v;
}

struct Signal
{
    std::vector<float> interleaved;
    int channels = 1;
    int sampleRate = 44100;
    std::size_t frames() const { return interleaved.size() / (std::size_t) channels; }
};

/** Mirrors synth() in make_cpp_fixtures.py. */
inline Signal synth (const sv::json::Value& s)
{
    const int sr = (int) s["sr"].asNumber();
    const auto n = (std::size_t) s["n"].asNumber();
    const std::string kind = s["kind"].asString();
    const double gain = s["gain"].isNumber() ? s["gain"].asNumber() : 1.0;
    std::vector<double> L (n, 0.0), R;
    const double pi = std::numbers::pi;
    if (kind == "kick")
    {
        const double fs = s["f_start"].asNumber(), fe = s["f_end"].asNumber(), tp = s["tau_p"].asNumber(), ta = s["tau_a"].asNumber();
        const auto nz = noise ((std::uint64_t) s["seed"].asNumber(), n);
        double acc = 0.0;
        for (std::size_t k = 0; k < n; ++k)
        {
            const double t = (double) k / sr;
            acc += fe + (fs - fe) * std::exp (-t / tp);
            L[k] = std::sin (2 * pi * acc / sr) * std::exp (-t / ta) + s["click"].asNumber() * nz[k] * std::exp (-t / 0.004);
        }
    }
    else if (kind == "chord")
    {
        const auto& notes = s["notes"].items();
        const double root = s["root"].asNumber(), tau = s["tau"].asNumber();
        const bool stereo = s["stereo"].asBool();
        if (stereo)
            R.assign (n, 0.0);
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            const double fr = 440.0 * std::pow (2.0, (root + notes[i].asNumber() - 69) / 12.0);
            for (std::size_t k = 0; k < n; ++k)
            {
                L[k] += 2.0 * std::fmod (0.1 * (double) i + (double) k * fr / sr, 1.0) - 1.0;
                if (stereo)
                    R[k] += 2.0 * std::fmod (0.2 * (double) i + (double) k * (fr * 1.003) / sr, 1.0) - 1.0;
            }
        }
        for (std::size_t k = 0; k < n; ++k)
        {
            const double e = std::exp (-((double) k / sr) / tau);
            L[k] = L[k] * e / (double) notes.size();
            if (stereo)
                R[k] = R[k] * e / (double) notes.size();
        }
    }
    else if (kind == "burst")
    {
        const auto nz = noise ((std::uint64_t) s["seed"].asNumber(), n);
        for (std::size_t k = 0; k < n; ++k)
            L[k] = nz[k] * std::exp (-((double) k / sr) / s["tau"].asNumber());
    }
    else if (kind == "tone")
    {
        for (std::size_t k = 0; k < n; ++k)
        {
            const double t = (double) k / sr;
            L[k] = std::sin (2 * pi * s["freq"].asNumber() * t) * std::exp (-t / s["tau"].asNumber());
        }
    }
    Signal out;
    out.sampleRate = sr;
    out.channels = R.empty() ? 1 : 2;
    out.interleaved.resize (n * (std::size_t) out.channels);
    for (std::size_t k = 0; k < n; ++k)
    {
        out.interleaved[k * (std::size_t) out.channels] = (float) (L[k] * gain);
        if (out.channels == 2)
            out.interleaved[k * 2 + 1] = (float) (R[k] * gain);
    }
    return out;
}

/** The fixture's signals and derived variants (trim, resample_poly), as make_cpp_fixtures.parity_audio(). */
inline std::map<std::string, Signal> paritySignals (const sv::json::Value& fx)
{
    std::map<std::string, Signal> out;
    for (const auto& s : fx["signals"].items())
        out[s["name"].asString()] = svtest::synth (s);
    for (const auto& d : fx["derived"].items())
    {
        const auto& src = out.at (d["source"].asString());
        Signal v;
        if (d["trim"].isNumber())
        {
            const auto cut = (std::size_t) d["trim"].asNumber() * (std::size_t) src.channels;
            v = src;
            v.interleaved.erase (v.interleaved.begin(), v.interleaved.begin() + (std::ptrdiff_t) cut);
        }
        else
        {
            const auto up = (std::int64_t) d["resample"].items()[0].asNumber(), down = (std::int64_t) d["resample"].items()[1].asNumber();
            v.channels = src.channels;
            v.sampleRate = (int) (src.sampleRate * up / down);
            std::vector<std::vector<double>> ch ((std::size_t) src.channels);
            for (int c = 0; c < src.channels; ++c)
            {
                std::vector<double> x (src.frames());
                for (std::size_t k = 0; k < x.size(); ++k)
                    x[k] = src.interleaved[k * (std::size_t) src.channels + (std::size_t) c];
                ch[(std::size_t) c] = sv::similarity::resamplePoly (x, up, down);
            }
            v.interleaved.resize (ch[0].size() * (std::size_t) v.channels);
            for (std::size_t k = 0; k < ch[0].size(); ++k)
                for (int c = 0; c < v.channels; ++c)
                    v.interleaved[k * (std::size_t) v.channels + (std::size_t) c] = (float) ch[(std::size_t) c][k];
        }
        out[d["name"].asString()] = std::move (v);
    }
    return out;
}

} // namespace svtest
