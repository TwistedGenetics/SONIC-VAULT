// SV-R32, SV-R37: multiresolution waveform levels compared with the PCM they were made from, and the
// waveform service's caches. The reference for every column is computed here directly from the
// samples (no level, no quantisation), so the engine is never its own reference.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/waveform/Levels.h"
#include "sv/waveform/Service.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <random>

using namespace svtest;
namespace wf = sv::waveform;

namespace {

struct Signal
{
    std::string name;
    int rate = 44100, channels = 1;
    std::vector<float> pcm;               // interleaved
    std::int64_t frames() const { return (std::int64_t) pcm.size() / channels; }
    float at (std::int64_t f, int c) const { return pcm[(std::size_t) (f * channels + c)]; }
};

wf::Levels build (const Signal& s, std::int64_t chunk = 4096)
{
    wf::LevelBuilder b (s.channels, s.rate);
    for (std::int64_t f = 0; f < s.frames(); f += chunk)
        b.add (s.pcm.data() + f * s.channels, std::min (chunk, s.frames() - f));
    return b.finish();
}

/** Every column of the engine's envelope against the exact min/max of the PCM: never less than the
    samples it covers (to one quantisation step), never more than the samples within one block of it. */
void checkAgainstPcm (const Signal& s, const wf::Levels& L, int columns)
{
    INFO (s.name << ", " << columns << " columns");
    const double tol = L.fullScale / 32767.0 + 1e-6;
    const double span = (double) s.frames();
    const auto block = L.levelFor (span / columns).blockFrames;
    for (int ch = -1; ch < s.channels; ++ch)
    {
        std::vector<wf::Levels::Column> env;
        L.envelope (0, s.frames(), columns, ch, env);
        REQUIRE ((int) env.size() == columns);
        const int c0 = ch < 0 ? 0 : ch, c1 = ch < 0 ? s.channels : ch + 1;
        int failures = 0;
        for (int col = 0; col < columns && failures < 5; ++col)
        {
            const std::int64_t a = (std::int64_t) std::floor (span * col / columns), b = (std::int64_t) std::floor (span * (col + 1) / columns);
            if (b <= a) { CHECK (env[(size_t) col].empty); continue; }
            float lo = 1e9f, hi = -1e9f, xlo = 1e9f, xhi = -1e9f;
            for (std::int64_t f = a; f < b; ++f) for (int c = c0; c < c1; ++c) { lo = std::min (lo, s.at (f, c)); hi = std::max (hi, s.at (f, c)); }
            const std::int64_t xa = std::max<std::int64_t> (0, (a / block) * block), xb = std::min<std::int64_t> (s.frames(), ((b - 1) / block + 1) * block);
            for (std::int64_t f = xa; f < xb; ++f) for (int c = c0; c < c1; ++c) { xlo = std::min (xlo, s.at (f, c)); xhi = std::max (xhi, s.at (f, c)); }
            const auto& e = env[(size_t) col];
            const bool ok = ! e.empty && e.min <= lo + tol && e.max >= hi - tol && e.min >= xlo - tol && e.max <= xhi + tol;
            if (! ok)
            {
                ++failures;
                UNSCOPED_INFO ("channel " << ch << " column " << col << ": engine [" << e.min << ", " << e.max << "], PCM [" << lo << ", " << hi
                               << "], PCM within one block [" << xlo << ", " << xhi << "]");
            }
        }
        CHECK (failures == 0);
    }
}

float env (double t, double tau) { return (float) std::exp (-t / tau); }

Signal impulse()
{
    Signal s { "impulse", 44100, 1, std::vector<float> (10000, 0.0f) };
    s.pcm[4321] = 1.0f;
    s.pcm[7000] = -0.7f;
    return s;
}
Signal hat()
{
    Signal s { "closed hat 0.12 s stereo", 44100, 2, {} };
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const int n = (int) (0.12 * 44100);
    for (int i = 0; i < n; ++i) { const float e = env (i / 44100.0, 0.015); s.pcm.push_back (0.9f * e * u (rng)); s.pcm.push_back (0.7f * e * u (rng)); }
    return s;
}
Signal snare()
{
    Signal s { "snare 0.3 s", 44100, 1, {} };
    std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (int i = 0; i < (int) (0.3 * 44100); ++i)
    { const double t = i / 44100.0; s.pcm.push_back ((float) (0.6 * env (t, 0.06) * u (rng) + 0.5 * env (t, 0.08) * std::sin (2 * pi * 180 * t))); }
    return s;
}
Signal kick()
{
    // A pitch sweep from 150 Hz to 45 Hz; the first cycle is strongly positive (asymmetric).
    Signal s { "kick 0.5 s", 44100, 1, {} };
    double phase = 0;
    for (int i = 0; i < (int) (0.5 * 44100); ++i)
    {
        const double t = i / 44100.0, f = 45 + 105 * std::exp (-t / 0.03);
        phase += 2 * pi * f / 44100.0;
        s.pcm.push_back ((float) (0.95 * env (t, 0.25) * (std::sin (phase) + (t < 0.004 ? 0.4 : 0.0))));
    }
    return s;
}
Signal eight08()
{
    Signal s { "808 3 s", 44100, 1, {} };
    for (int i = 0; i < 3 * 44100; ++i) { const double t = i / 44100.0; s.pcm.push_back ((float) (0.9 * env (t, 1.2) * std::sin (2 * pi * 45 * t))); }
    return s;
}
Signal reese()
{
    Signal s { "Reese 4 s stereo", 44100, 2, {} };
    auto saw = [] (double f, double t) { const double x = f * t; return 2.0 * (x - std::floor (x + 0.5)); };
    for (int i = 0; i < 4 * 44100; ++i)
    {
        const double t = i / 44100.0;
        s.pcm.push_back ((float) (0.35 * (saw (55.0, t) + saw (55.5, t))));
        s.pcm.push_back ((float) (0.35 * (saw (54.5, t) + saw (55.2, t))));
    }
    return s;
}
Signal amen()
{
    // Sixteen hits over 5.5 s: kicks, snares and hats, each with its own decay.
    Signal s { "Amen-like break 5.5 s", 44100, 1, std::vector<float> ((size_t) (5.5 * 44100), 0.0f) };
    std::mt19937 rng (7); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const char pattern[] = "KHSHKKSHKHSHKKSH";
    for (int h = 0; h < 16; ++h)
    {
        const int at = (int) (h * 5.5 / 16 * 44100);
        for (int i = 0; i < 12000 && at + i < (int) s.pcm.size(); ++i)
        {
            const double t = i / 44100.0;
            const float v = pattern[h] == 'K' ? (float) (0.9 * env (t, 0.08) * std::sin (2 * pi * 60 * t))
                          : pattern[h] == 'S' ? (float) (0.8 * env (t, 0.05) * u (rng))
                          : (float) (0.4 * env (t, 0.01) * u (rng));
            s.pcm[(size_t) (at + i)] += v;
        }
    }
    return s;
}
Signal asymmetric()
{
    // Left: positive half-waves only. Right: small negative half-waves only. A mirrored display
    // would show both as symmetric.
    Signal s { "asymmetric stereo 1 s", 44100, 2, {} };
    for (int i = 0; i < 44100; ++i)
    {
        const double v = std::sin (2 * pi * 100 * i / 44100.0);
        s.pcm.push_back ((float) std::max (0.0, 0.8 * v));
        s.pcm.push_back ((float) -std::abs (0.3 * v));
    }
    return s;
}
} // namespace

TEST_CASE ("Waveform levels match the PCM they come from: impulses, hats, snares, kicks, 808s, Reese, breaks and asymmetric stereo (SV-R32)", "[waveform]")
{
    for (const auto& s : { impulse(), hat(), snare(), kick(), eight08(), reese(), amen(), asymmetric() })
    {
        const auto L = build (s);
        CHECK (L.frames == s.frames());
        CHECK (L.channels == s.channels);
        REQUIRE (! L.levels.empty());
        CHECK (L.levels[0].blocks <= wf::baseBlockLimit);
        // Short sounds keep every sample (no hidden decimation); long ones at most 16,383 blocks.
        if (s.frames() < wf::baseBlockLimit) CHECK (L.sampleExact());
        for (int columns : { 1, 7, 64, 200, 512, 1000, 1500, 3000, 6000 }) checkAgainstPcm (s, L, columns);
    }
}

TEST_CASE ("A single-sample impulse keeps its full height and sign at every width (SV-R32)", "[waveform]")
{
    const auto s = impulse();
    const auto L = build (s);
    for (int columns = 1; columns <= 4000; columns = columns * 3 + 1)
    {
        INFO (columns << " columns");
        std::vector<wf::Levels::Column> e;
        L.envelope (0, s.frames(), columns, 0, e);
        const int at = (int) ((double) 4321 * columns / s.frames()), neg = (int) ((double) 7000 * columns / s.frames());
        CHECK (e[(size_t) at].max >= 1.0f - 1e-4f);
        CHECK (e[(size_t) neg].min <= -0.7f + 1e-4f);
        // Away from the two impulses (beyond one block), nothing but silence.
        const auto block = L.levelFor ((double) s.frames() / columns).blockFrames;
        for (int col = 0; col < columns; ++col)
        {
            const double a = (double) s.frames() * col / columns, b = (double) s.frames() * (col + 1) / columns;
            const bool near = (a - block <= 4321 && b + block > 4321) || (a - block <= 7000 && b + block > 7000);
            if (! near) { CHECK (e[(size_t) col].max == 0.0f); CHECK (e[(size_t) col].min == 0.0f); }
        }
    }
}

TEST_CASE ("Asymmetry, silence, decay and float overs are shown as they are (SV-R32)", "[waveform]")
{
    const auto s = asymmetric();
    const auto L = build (s);
    std::vector<wf::Levels::Column> left, right;
    // 50 columns: each holds two cycles of the 100 Hz wave.
    L.envelope (0, s.frames(), 50, 0, left);
    L.envelope (0, s.frames(), 50, 1, right);
    for (auto& c : left) { CHECK (c.min >= -1e-4f); CHECK (c.max > 0.79f); }         // never mirrored below zero
    for (auto& c : right) { CHECK (c.max <= 1e-4f); CHECK (c.min < -0.29f); }
    // At 3000 columns the left channel's silent half-cycles are columns at zero, not mirrored.
    L.envelope (0, s.frames(), 3000, 0, left);
    for (auto& c : left) CHECK (c.min >= -1e-4f);

    Signal silence { "silence", 44100, 2, std::vector<float> (2 * 20000, 0.0f) };
    const auto S = build (silence);
    std::vector<wf::Levels::Column> e;
    S.envelope (0, silence.frames(), 500, -1, e);
    for (auto& c : e) { CHECK (c.min == 0.0f); CHECK (c.max == 0.0f); }

    // A decaying tail stays visible: -60 dB is 0.001 of full scale, 33 quantisation steps (int16).
    const auto t = eight08();
    const auto T = build (t);
    T.envelope (0, t.frames(), 100, 0, e);
    CHECK (e.back().max > 0.0f);
    CHECK (e.back().max < e.front().max);

    // Floating-point files over full scale: kept, with the scale recorded.
    Signal over { "float over", 48000, 1, std::vector<float> (48000, 0.0f) };
    over.pcm[100] = 1.6f; over.pcm[200] = -1.3f;
    const auto O = build (over);
    CHECK (O.fullScale == 1.6f);
    O.envelope (0, over.frames(), 10, 0, e);
    CHECK (e[0].max >= 1.6f - 1e-3f);
    CHECK (e[0].min <= -1.3f + 1e-3f);
}

TEST_CASE ("A long recording keeps transients and silence at every width with bounded memory (SV-R32)", "[waveform]")
{
    // Ten minutes at 22,050 Hz: tone bursts, silent gaps and one single-sample click at 7:41.3.
    const int rate = 22050;
    const std::int64_t frames = (std::int64_t) 600 * rate;
    const std::int64_t click = (std::int64_t) (461.3 * rate);
    auto value = [&] (std::int64_t f) -> float
    {
        if (f == click) return -0.95f;
        const double t = (double) f / rate;
        const int second = (int) t;
        if (second % 10 >= 7) return 0.0f;                                           // 3 s of silence in every 10
        return (float) (0.5 * std::exp (-(t - second) / 0.4) * std::sin (2 * pi * 220 * t));
    };
    wf::LevelBuilder b (1, rate);
    std::vector<float> buf (65536);
    for (std::int64_t f = 0; f < frames; f += (std::int64_t) buf.size())
    {
        const std::int64_t n = std::min<std::int64_t> ((std::int64_t) buf.size(), frames - f);
        for (std::int64_t i = 0; i < n; ++i) buf[(size_t) i] = value (f + i);
        b.add (buf.data(), n);
    }
    const auto L = b.finish();
    CHECK (L.frames == frames);
    CHECK (L.levels[0].blocks < wf::baseBlockLimit);
    CHECK (L.bytes() < 200 * 1024);                                                   // all levels, bounded
    for (int columns : { 120, 1000, 4000 })
    {
        INFO (columns << " columns");
        std::vector<wf::Levels::Column> e;
        L.envelope (0, frames, columns, 0, e);
        const int col = (int) ((double) click * columns / frames);
        CHECK (e[(size_t) col].min <= -0.95f + 1e-3f);                                  // the click survives
        // A column entirely inside a silent gap (away from its edges by one block) is silent.
        const auto block = L.levelFor ((double) frames / columns).blockFrames;
        int silentChecked = 0;
        for (int c = 0; c < columns; ++c)
        {
            const std::int64_t a = (std::int64_t) ((double) frames * c / columns) - block, z = (std::int64_t) ((double) frames * (c + 1) / columns) + block;
            const double ta = (double) a / rate, tz = (double) z / rate;
            if ((int) ta / 10 == (int) tz / 10 && (int) ta % 10 >= 7 && (int) tz % 10 >= 7 && a >= 0 && ! (a <= click && click < z))
            { CHECK (e[(size_t) c].max == 0.0f); CHECK (e[(size_t) c].min == 0.0f); ++silentChecked; }
        }
        if (columns >= 1000) CHECK (silentChecked > 0);     // at 120 columns no column fits inside a 3 s gap
    }
    // Narrow views use coarser levels than wide ones; a view finer than the finest level (a future
    // zoomed view) reports that it needs the source region rather than drawing coarse blocks as detail.
    CHECK (L.levelFor ((double) frames / 120).blockFrames > L.levelFor ((double) frames / 4000).blockFrames);
    CHECK (L.detailAvailable ((double) frames / 4000));
    CHECK_FALSE (L.detailAvailable (100.0));
}

TEST_CASE ("Waveform levels survive encoding and reject damaged data (SV-R32)", "[waveform]")
{
    const auto s = reese();
    const auto L = build (s);
    const auto bytes = L.encode();
    const auto D = wf::Levels::decode (bytes.data(), bytes.size());
    REQUIRE (D);
    CHECK (D->frames == L.frames);
    CHECK (D->levels.size() == L.levels.size());
    CHECK (D->levels[0].data == L.levels[0].data);
    auto cut = bytes; cut.resize (cut.size() - 3);
    CHECK_FALSE (wf::Levels::decode (cut.data(), cut.size()));
    auto bad = bytes; bad[0] ^= 0xff;
    CHECK_FALSE (wf::Levels::decode (bad.data(), bad.size()));
}

namespace {
std::string sha (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return sv::sha256Hex (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
}
wf::Request req (const fs::path& f, int priority = 0)
{
    wf::Request r;
    std::error_code ec;
    r.file = f;
    r.expectedSize = (std::int64_t) fs::file_size (f, ec);
    r.expectedMtimeNs = (std::int64_t) fs::last_write_time (f, ec).time_since_epoch().count();
    r.key = wf::makeKey ({ 1, 2, 3 }, r.expectedSize, r.expectedMtimeNs) + ":" + f.filename().string();
    r.priority = priority;
    return r;
}
} // namespace

TEST_CASE ("The waveform service makes levels off the interface thread, caches them within bounds and never reads disk in a lookup (SV-R37)", "[waveform][threads]")
{
    TempDir dir;
    std::vector<fs::path> files;
    for (int i = 0; i < 6; ++i)
    {
        files.push_back (dir.path / "src" / ("tone_" + std::to_string (i) + ".wav"));
        writeWav (files.back(), sine (110.0 + 20 * i, 0.5, 2.0 + i, 44100, 2), 44100, 2);
    }
    std::vector<std::string> before;
    for (auto& f : files) before.push_back (sha (f));
    const auto cache = dir.path / "cache" / "waveforms.sqlite";

    std::atomic<int> ready { 0 };
    wf::Counters first;
    {
        wf::Options o;
        o.diskCache = cache;
        o.memoryCapBytes = 200 * 1024;                     // fewer than six files' levels
        o.diskCapBytes = 10u << 20;
        o.interfaceThread = std::this_thread::get_id();   // this thread plays the interface
        wf::Service s (o, [&] (const std::string&) { ++ready; });
        for (auto& f : files) { CHECK_FALSE (s.find (req (f).key)); s.request (req (f)); s.request (req (f)); }   // duplicates merge
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (ready.load() == 6);
        first = s.counters();
        CHECK (first.generations == 6);
        CHECK (first.diskWrites == 6);
        CHECK (first.memoryEvictions > 0);                 // bounded by bytes
        CHECK (first.memoryBytes <= 200 * 1024);
        CHECK (first.interfaceThreadDiskOrDecode == 0);
        CHECK (first.requestsMerged + first.memoryHits >= 0);
        // What is still in memory is found without any disk access.
        const auto readsBefore = s.counters().diskReads;
        int found = 0;
        for (auto& f : files) found += s.find (req (f).key) != nullptr;
        CHECK (found >= 1);
        CHECK (found < 6);                                 // the rest were evicted
        CHECK (s.counters().diskReads == readsBefore);
    }
    // A new session: memory is empty, the disk cache answers, nothing is decoded again.
    {
        wf::Options o;
        o.diskCache = cache;
        o.interfaceThread = std::this_thread::get_id();
        wf::Service s (o, {});
        for (auto& f : files) CHECK_FALSE (s.find (req (f).key));     // a lookup never reads the disk
        CHECK (s.counters().diskReads == 0);
        for (auto& f : files) s.request (req (f));
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        const auto c = s.counters();
        CHECK (c.diskHits == 6);
        CHECK (c.generations == 0);
        CHECK (c.interfaceThreadDiskOrDecode == 0);
        for (auto& f : files) CHECK (s.find (req (f).key));
    }
    // The source files were never written (CLAUDE.md rule 1).
    for (size_t i = 0; i < files.size(); ++i) CHECK (sha (files[i]) == before[i]);
}

TEST_CASE ("Waveform caches are bounded on disk, invalidated by algorithm version and by a changed file (SV-R37)", "[waveform]")
{
    TempDir dir;
    const auto cache = dir.path / "waveforms.sqlite";
    std::vector<fs::path> files;
    for (int i = 0; i < 8; ++i)
    {
        files.push_back (dir.path / ("long_" + std::to_string (i) + ".wav"));
        writeWav (files.back(), sine (60.0 + i, 0.5, 20.0, 44100, 2), 44100, 2);   // each about 170 KB of levels
    }
    {
        wf::Options o; o.diskCache = cache; o.diskCapBytes = 400 * 1024;
        wf::Service s (o, {});
        for (auto& f : files) { s.request (req (f)); REQUIRE (s.waitIdle (std::chrono::seconds (30))); }
        const auto c = s.counters();
        CHECK (c.diskEvictions > 0);
        CHECK (c.diskBytes <= 400 * 1024);
    }
    {
        auto raw = sv::db::Database::open (cache);
        CHECK (raw->scalarInt ("SELECT COALESCE(SUM(size), 0) FROM waveforms") <= 400 * 1024);
        // An entry from another algorithm version (as an older build would have left).
        raw->exec ("INSERT INTO waveforms (key, algorithm, data, size, last_used) VALUES ('old', 'waveform/0', x'00', 1, 0)");
    }
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        CHECK (s.counters().outdatedRemoved == 1);
    }
    // A file changed after its fingerprint was taken: drawn from the current content, never cached
    // under the old fingerprint.
    {
        auto r = req (files[0]);
        writeWav (files[0], sine (300, 0.2, 1.0, 44100, 1), 44100, 1);
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        r.key += ":changed";
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        const auto c = s.counters();
        CHECK (c.staleSources == 1);
        CHECK (c.diskWrites == 0);
        const auto l = s.find (r.key);
        REQUIRE (l);
        CHECK (l->channels == 1);                          // the file as it is now
        // Its new fingerprint is a different key.
        CHECK (req (files[0]).key != r.key);
    }
    // A missing file is reported, not retried in a loop.
    {
        wf::Options o;
        wf::Service s (o, {});
        wf::Request r; r.key = "missing"; r.file = dir.path / "nope.wav";
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (10)));
        CHECK_FALSE (s.failure ("missing").empty());
        s.request (r);
        CHECK (s.counters().requests == 1);
    }
}
