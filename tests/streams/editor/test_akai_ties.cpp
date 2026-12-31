// The PROTOTYPE tg.akai.*/2 (D-70): a fixed rule for joins that fit equally well. Not part of the app (tests/dsp/akai/AkaiStretch2.h).
// The rule and the criteria T1 to T10 are in docs/research/editor/AKAI-TIE-CRITERIA-1.md and -2.md; T1 to T7 are measured by tests/dsp/akai/ties.py.
#include "AkaiStretch2.h"
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include <catch2/catch_test_macros.hpp>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace dsp = sv::dsp;
using Channels = std::vector<std::vector<double>>;

namespace {

constexpr dsp::AkaiMode modes[] = { dsp::AkaiMode::classic, dsp::AkaiMode::revised, dsp::AkaiMode::hard };
constexpr double ratios[] = { 0.25, 0.8, 1.0, 1.25, 4.0 };

Channels noise (std::int64_t frames, int channels, std::int64_t seed)
{
    const auto v = svtest::editor::integerSignal ("lcg", frames, channels, seed);
    Channels out ((std::size_t) channels);
    for (std::size_t i = 0; i < v.size(); ++i) out[i % (std::size_t) channels].push_back ((double) v[i] / 32768.0);
    return out;
}

template <class Stretcher>
std::optional<Channels> run (const Channels& in, dsp::AkaiMode mode, double ratio, int cycle, double rate, std::vector<dsp::AkaiStretcher::Join>* joins = nullptr)
{
    Stretcher s (mode, cycle);
    dsp::StretchRequest q;
    q.sampleRate = rate; q.channels = (int) in.size(); q.timeRatio = ratio;
    const auto n = std::max<std::int64_t> (1, (std::int64_t) std::nearbyint ((double) in[0].size() * ratio));
    Channels out (in.size(), std::vector<double> ((std::size_t) n, 99.0));
    std::vector<const double*> from;
    std::vector<double*> to;
    for (const auto& c : in) from.push_back (c.data());
    for (auto& c : out) to.push_back (c.data());
    if (! s.process (q, from.data(), (std::int64_t) in[0].size(), to.data(), n, nullptr)) return std::nullopt;
    if (joins) *joins = s.joins();
    return out;
}
constexpr auto second = run<dsp::proto::AkaiStretcher2>;
constexpr auto first = run<dsp::AkaiStretcher>;

Channels nearTie (int period)
{
    const auto bytes = svtest::editor::readText (svtest::editor::dataDir() / ("akai_near_tie_" + std::to_string (period) + ".f32"));
    Channels in (1);
    for (std::size_t i = 0; i + 4 <= bytes.size(); i += 4)
    {
        std::uint32_t u = 0;
        for (std::size_t b = 0; b < 4; ++b) u |= (std::uint32_t) (unsigned char) bytes[i + b] << (8 * b);
        float v;
        std::memcpy (&v, &u, 4);
        in[0].push_back ((double) v);
    }
    return in;
}

} // namespace

TEST_CASE ("akai /2 prototype: of equally good places the earliest is taken, also when the sound differs in its last bits", "[editor][akai][golden][print-on-pass]")
{
    const auto path = svtest::editor::dataDir() / "akai_near_ties_2_linux.json";
    sv::json::Value recording, record = sv::json::Value::object();
    if (std::filesystem::exists (path)) recording = svtest::editor::readJson (path);
    int same = 0, cases = 0;
    for (const auto& [period, ratio] : { std::pair { 100, 1.0375 }, std::pair { 45, 1.618 } })
    {
        const auto measured = nearTie (period);
        REQUIRE (measured[0].size() == (std::size_t) (22050 / period * period));
        auto repeated = measured, coarse = measured;
        for (std::size_t i = (std::size_t) period; i < repeated[0].size(); ++i) repeated[0][i] = repeated[0][i - (std::size_t) period];
        for (auto& v : coarse[0]) v = std::nearbyint (v * 32768.0) / 32768.0;
        std::vector<dsp::AkaiStretcher::Join> a, b, c;
        const auto out = second (measured, dsp::AkaiMode::revised, ratio, 2000, 44100, &a);
        REQUIRE (out);
        REQUIRE (second (repeated, dsp::AkaiMode::revised, ratio, 2000, 44100, &b));
        REQUIRE (second (coarse, dsp::AkaiMode::revised, ratio, 2000, 44100, &c));
        std::string moves;
        for (std::size_t k = 1; k < a.size(); ++k)
        {
            const auto centre = (std::int64_t) std::floor ((double) a[k].out / ratio), d = a[k].source - centre;
            moves += (k > 1 ? " " : "") + std::to_string (d);
            CHECK (a[k].source == b[k].source);
            CHECK (a[k].source == c[k].source);
            // one period earlier would fit as well, so it must be out of reach
            if (a[k].source + 601 < (std::int64_t) measured[0].size()) CHECK (d - period < -100);
        }
        std::string bytes;
        for (double v : (*out)[0]) { std::uint64_t u; std::memcpy (&u, &v, 8); for (int i = 0; i < 8; ++i) bytes += (char) (u >> (8 * i) & 255); }
        for (const auto& [what, value] : { std::pair<std::string, std::string> { "moved by", moves }, { "output SHA-256", sv::sha256Hex (bytes) } })
        {
            const auto name = "revised/2 (prototype), period " + std::to_string (period) + ": " + what;
            const auto& want = recording[name];
            const bool equal = want.isString() && want.asString() == value;
            record.set (name, value);
            std::cout << name << ": " << value << " | " << (equal ? "EQUAL to Linux" : want.isString() ? "DIFFERS from Linux: " + want.asString() : "NO RECORDING") << "\n";
            ++cases;
            same += equal ? 1 : 0;
        }
    }
    std::cout << "near ties, /2: " << same << " of " << cases << " equal to the recording made on Linux" << std::endl;
    if (const char* to = std::getenv ("SV_WRITE_AKAI_NEAR_TIES_2")) std::ofstream (to) << sv::json::write (record) << "\n";
    else CHECK (same == cases);
}

TEST_CASE ("akai /2 prototype T7, T9: Classic and Hard are /1; every sound gives finite output no louder than itself; channels share their joins", "[editor][akai]")
{
    for (const auto mode : modes)
        for (int cycle : { 20, 100, 2000 })
            for (std::int64_t n : { 1, 2, 3, 19, 20, 21, 99, 100, 101, 1999, 2000, 2001, 4001 })
                for (double ratio : ratios)
                    for (double scale : { 0.0, 1.0, (double) FLT_TRUE_MIN * 32768, 1e6 })
                    {
                        auto in = noise (n, 2, 5);
                        for (auto& c : in) for (auto& v : c) v = (double) (float) (v * scale);
                        const auto out = second (in, mode, ratio, cycle, 44100, nullptr);
                        INFO (dsp::proto::akaiMethod2 (mode) << " cycle " << cycle << ", " << n << " frames x " << ratio << ", scale " << scale);
                        REQUIRE (out);
                        if (mode != dsp::AkaiMode::revised) CHECK (out == first (in, mode, ratio, cycle, 44100, nullptr));
                        bool sound = true;
                        double top = 0;
                        for (const auto& c : in) for (double v : c) top = std::max (top, std::abs (v));
                        for (const auto& c : *out) for (double v : c) sound = sound && std::abs (v) <= top * (1 + 1e-12) && std::fpclassify (v) != FP_SUBNORMAL;
                        CHECK (sound);
                    }
    for (int rate : { 44100, 48000, 96000 })
        for (double ratio : ratios)
        {
            const auto in = noise (rate / 10, 2, 21);
            const auto alone = second ({ in[0] }, dsp::AkaiMode::revised, ratio, 1000, rate, nullptr), twice = second ({ in[0], in[0] }, dsp::AkaiMode::revised, ratio, 1000, rate, nullptr);
            CHECK (((*twice)[0] == (*twice)[1] && (*twice)[0] == (*alone)[0]));
            const auto a = second (in, dsp::AkaiMode::revised, ratio, 1000, rate, nullptr), b = second ({ in[1], in[0] }, dsp::AkaiMode::revised, ratio, 1000, rate, nullptr);
            CHECK (((*a)[0] == (*b)[1] && (*a)[1] == (*b)[0]));
        }
}

TEST_CASE ("akai /2 prototype: the app's own stretcher is still /1", "[editor][akai]")
{
    // a recipe names a mode, never a method, and the renderer builds this class for it
    for (const auto m : modes) CHECK (std::string (dsp::AkaiStretcher (m, 1000).info().algorithmId).back() == '1');
}
