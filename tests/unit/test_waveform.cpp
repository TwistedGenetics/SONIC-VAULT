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
#include <atomic>
#include <cstring>
#include <limits>
#include <mutex>
#include <set>
#include <thread>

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

TEST_CASE ("Rendered sounds: one at a time, dropped when nobody looks, held back for what is urgent, cached by their key (D-61)", "[waveform][threads][render]")
{
    TempDir dir;
    const auto cache = dir.path / "cache" / "waveforms.sqlite";
    std::atomic<int> atOnce { 0 }, most { 0 }, started { 0 }, ready { 0 };
    std::atomic<bool> urgent { false };
    std::mutex order;
    std::vector<std::string> madeInOrder;
    // `ms` of work in steps, asking between them whether it is still wanted, as the renderer does
    auto sound = [&] (const std::string& key, int ms, int priority = 1, std::string fails = {})
    {
        wf::Request r;
        r.key = key;
        r.priority = priority;
        r.make = [&, key, ms, fails] (const wf::Request::Unwanted& unwanted, std::string& error) -> std::shared_ptr<const wf::Levels>
        {
            ++started;
            const int now = ++atOnce;
            for (int seen = most; now > seen && ! most.compare_exchange_weak (seen, now);) {}
            struct End { std::atomic<int>& n; ~End() { --n; } } end { atOnce };
            for (int i = 0; i < ms; i += 2) { if (unwanted()) return nullptr; std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
            if (! fails.empty()) { error = fails; return nullptr; }
            { std::lock_guard<std::mutex> g (order); madeInOrder.push_back (key); }
            wf::LevelBuilder b (1, 44100);
            const std::vector<float> x { 0.25f, -0.5f, 0.125f };
            b.add (x.data(), 3);
            return std::make_shared<const wf::Levels> (b.finish());
        };
        return r;
    };
    wf::Options o;
    o.diskCache = cache;
    o.interfaceThread = std::this_thread::get_id();
    o.holdRenders = [&] { return urgent.load(); };
    o.retryTransientAfter = std::chrono::milliseconds (50);
    {
        wf::Service s (o, [&] (const std::string&) { ++ready; });
        for (int i = 0; i < 8; ++i) s.request (sound ("row " + std::to_string (i), 10));
        s.request (sound ("strip", 10, 10));
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (most == 1);                                                  // never two at once
        CHECK (ready == 9);
        CHECK (s.counters().renders == 9);
        CHECK (s.counters().generations == 0);
        REQUIRE (s.find ("row 3"));
        CHECK (s.find ("row 3")->frames == 3);
        CHECK (madeInOrder.back() == "row 7");                              // from the top of what is in view
        // 3,000 asked for while scrolling: only what is still in view is made
        const int before = started;
        for (int i = 0; i < 3000; ++i)
        {
            s.request (sound ("far " + std::to_string (i), 20));
            if (i % 20 == 19) { std::set<std::string> view; for (int k = i - 19; k <= i; ++k) view.insert ("far " + std::to_string (k)); s.keepRenders (view); }
        }
        REQUIRE (s.waitIdle (std::chrono::seconds (60)));
        CHECK (started - before <= 60);
        CHECK (s.counters().rendersDropped >= 2900);
        for (int k = 2980; k < 3000; ++k) CHECK (s.find ("far " + std::to_string (k)));
        CHECK_FALSE (s.find ("far 1500"));
        // a running one that is no longer wanted stops; wanted again, it is made
        s.request (sound ("long", 2000));
        while (atOnce == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        const auto t0 = std::chrono::steady_clock::now();
        s.keepRenders ({});
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds (1000));
        CHECK_FALSE (s.find ("long"));
        CHECK (s.failure ("long").empty());
        s.request (sound ("long", 4));
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (s.find ("long"));
        // something urgent: nothing is rendered meanwhile, also not the rest of one that has begun
        urgent = true;
        const auto had = s.counters().renders;
        s.request (sound ("patient", 4));
        std::this_thread::sleep_for (std::chrono::milliseconds (150));
        CHECK (s.counters().renders == had);
        urgent = false;
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (s.find ("patient"));
        // one that cannot be made says why, and tells the interface; it is not tried again at every paint
        const int told = ready;
        s.request (sound ("impossible", 2, 1, "The fade out (5.65 s) is longer than the sound (2.83 s)."));
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (s.failure ("impossible") == "The fade out (5.65 s) is longer than the sound (2.83 s).");
        CHECK (ready == told + 1);
        const int tried = started;
        s.request (sound ("impossible", 2));
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (started == tried);
        s.request (sound ("away", 2, 1, "the file is not available"));     // that may pass: tried again after a while
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        std::this_thread::sleep_for (std::chrono::milliseconds (80));
        s.request (sound ("away", 2));
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (s.find ("away"));
        CHECK (s.counters().interfaceThreadDiskOrDecode == 0);
    }
    // the next session finds them in the same cache file: nothing is rendered again
    {
        const int before = started;
        wf::Service s (o, {});
        s.request (sound ("row 3", 10));
        REQUIRE (s.waitIdle (std::chrono::seconds (5)));
        CHECK (s.find ("row 3"));
        CHECK (started == before);
        CHECK (s.counters().diskHits == 1);
        s.request (sound ("stopped at the end", 5000));                     // closing does not wait for it
        std::this_thread::sleep_for (std::chrono::milliseconds (20));
    }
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

// ---- final corrective cycle: SV-R39 (envelope precision), SV-R40 (cache robustness), failures -----

namespace {
/** The exact per-column bounds from the PCM (the reference), and the bounds within the finest block
    at each edge (the most the envelope may reach). */
void checkPrecision (const Signal& s, const wf::Levels& L, std::int64_t start, std::int64_t end, int columns)
{
    INFO (s.name << ", frames " << start << "-" << end << ", " << columns << " columns");
    const double step = L.fullScale / 32767.0;
    const std::int64_t fb = L.levels[0].blockFrames;
    const double span = (double) (end - start);
    for (int ch = -1; ch < s.channels; ++ch)
    {
        std::vector<wf::Levels::Column> env;
        L.envelope (start, end, columns, ch, env);
        const int c0 = ch < 0 ? 0 : ch, c1 = ch < 0 ? s.channels : ch + 1;
        int failures = 0;
        for (int col = 0; col < columns && failures < 5; ++col)
        {
            const std::int64_t a = start + (std::int64_t) std::floor (span * col / columns), b = start + (std::int64_t) std::floor (span * (col + 1) / columns);
            if (b <= a) continue;
            float lo = 1e9f, hi = -1e9f, xlo = 1e9f, xhi = -1e9f;
            for (std::int64_t f = a; f < b; ++f) for (int c = c0; c < c1; ++c) { lo = std::min (lo, s.at (f, c)); hi = std::max (hi, s.at (f, c)); }
            const std::int64_t xa = a / fb * fb, xb = std::min<std::int64_t> (s.frames(), ((b - 1) / fb + 1) * fb);
            for (std::int64_t f = xa; f < xb; ++f) for (int c = c0; c < c1; ++c) { xlo = std::min (xlo, s.at (f, c)); xhi = std::max (xhi, s.at (f, c)); }
            const auto& e = env[(size_t) col];
            // Contains every sample exactly; reaches no further than the finest block at each edge,
            // plus less than one quantisation step (and the float rounding of the result).
            const bool ok = ! e.empty && e.min <= lo && e.max >= hi && e.min >= xlo - step - 1e-6 && e.max <= xhi + step + 1e-6;
            if (! ok)
            {
                ++failures;
                UNSCOPED_INFO ("channel " << ch << " column " << col << ": engine [" << e.min << ", " << e.max << "], PCM [" << lo << ", " << hi
                               << "], within the finest block [" << xlo << ", " << xhi << "]");
            }
        }
        CHECK (failures == 0);
    }
}

Signal longRecording()
{
    // Two minutes at 8 kHz (960,000 frames): finest block 64 frames, five coarser levels.
    Signal s { "long recording 2 min", 8000, 1, {} };
    std::mt19937 rng (11); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (int i = 0; i < 120 * 8000; ++i)
    {
        const double t = i / 8000.0;
        const int second = (int) t;
        s.pcm.push_back (second % 3 == 2 ? 0.0f : (float) (0.6 * std::exp (-(t - second) / 0.3) * u (rng)));
    }
    s.pcm[123457] = 0.99f;    // single-sample clicks off the block grid
    s.pcm[700001] = -0.97f;
    return s;
}

/** Re-signs a blob after an edit, as a faulty or hostile writer would (so validation, not the
    checksum, has to catch it). */
void resign (std::vector<std::uint8_t>& b)
{
    const auto h = sv::xxh3_128 (b.data(), b.size() - 16);
    std::memcpy (b.data() + b.size() - 16, h.bytes.data(), 16);
}
} // namespace

TEST_CASE ("Every column contains its samples exactly and reaches beyond them only within the finest block at its edges (SV-R39)", "[waveform][precision]")
{
    std::mt19937 rng (17);
    for (const auto& s : { impulse(), hat(), snare(), kick(), eight08(), reese(), amen(), asymmetric(), longRecording() })
    {
        const auto L = build (s);
        for (int columns : { 1, 3, 64, 260, 1000, 1600, 4096, 9000 }) checkPrecision (s, L, 0, s.frames(), columns);
        // Views of part of the file (zoomed), at odd offsets.
        for (int i = 0; i < 6; ++i)
        {
            std::uniform_int_distribution<std::int64_t> pos (0, s.frames() - 2);
            const std::int64_t a = pos (rng), b = std::min (s.frames(), a + 1 + pos (rng) / 3);
            checkPrecision (s, L, a, b, 1 + (int) (rng() % 1200));
        }
    }
}

TEST_CASE ("A transient on a column boundary is drawn in its own column only, and quantisation never cuts a sample (SV-R39)", "[waveform][precision]")
{
    // 10,000 frames (every sample kept) in 100 columns of 100 frames; impulses on the first frame of
    // column 41 and the last frame of column 58, off the 16-frame block grid. Earlier, columns read
    // whole blocks of up to a quarter column, so each impulse also showed in the neighbouring column
    // (build cd65325d: column 40 showed 0.900, column 59 showed -0.800).
    Signal s { "boundary impulses", 44100, 1, std::vector<float> (10000, 0.0f) };
    s.pcm[4100] = 0.9f;
    s.pcm[5899] = -0.8f;
    const auto L = build (s);
    REQUIRE (L.sampleExact());
    std::vector<wf::Levels::Column> e;
    L.envelope (0, 10000, 100, 0, e);
    CHECK (e[41].max >= 0.9f);
    CHECK (e[40].max == 0.0f);
    CHECK (e[58].min <= -0.8f);
    CHECK (e[59].min == 0.0f);
    // Values just under a quantisation step boundary: the drawn minimum is never above the sample
    // (build cd65325d: 1,365 of these 1,999 samples lay outside their column, by under 0.001 step).
    Signal q { "near steps", 44100, 1, {} };
    for (int k = 1; k < 2000; ++k) q.pcm.push_back ((float) ((k * 7 % 32000 - 0.0004) / 32767.0) * (k % 2 ? 1.0f : -1.0f));
    const auto Q = build (q);
    std::vector<wf::Levels::Column> qe;
    Q.envelope (0, q.frames(), q.frames(), 0, qe);   // one column per sample
    int cut = 0;
    for (std::int64_t f = 0; f < q.frames(); ++f) cut += qe[(size_t) f].min > q.at (f, 0) || qe[(size_t) f].max < q.at (f, 0);
    CHECK (cut == 0);
}

TEST_CASE ("NaN and infinite samples are counted and drawn at full scale, never as numbers (SV-R39)", "[waveform][precision]")
{
    Signal s { "non-finite", 48000, 1, std::vector<float> (4800, 0.25f) };
    s.pcm[1000] = std::numeric_limits<float>::quiet_NaN();
    s.pcm[3000] = std::numeric_limits<float>::infinity();
    s.pcm[3500] = -std::numeric_limits<float>::infinity();
    const auto L = build (s);
    CHECK (L.nonFinite == 3);
    CHECK (L.fullScale == 1.0f);                       // from the finite samples only
    std::vector<wf::Levels::Column> e;
    L.envelope (0, s.frames(), 48, 0, e);              // 100 frames per column
    for (auto& c : e) { CHECK (std::isfinite (c.min)); CHECK (std::isfinite (c.max)); }
    CHECK (e[10].min <= -1.0f); CHECK (e[10].max >= 1.0f);      // NaN: the full height
    CHECK (e[30].max >= 1.0f); CHECK (e[30].min > 0.2f);        // +inf
    CHECK (e[35].min <= -1.0f); CHECK (e[35].max < 0.3f);       // -inf
    const auto bytes = L.encode();
    const auto D = wf::Levels::decode (bytes.data(), bytes.size());
    REQUIRE (D);
    CHECK (D->nonFinite == 3);
}

TEST_CASE ("Damaged, truncated, altered or inconsistent cache entries are rejected, never drawn (SV-R40)", "[waveform][cache]")
{
    std::mt19937 rng (23);
    for (const auto& s : { impulse(), reese(), longRecording() })
    {
        INFO (s.name);
        const auto L = build (s);
        const auto good = L.encode();
        const auto D = wf::Levels::decode (good.data(), good.size());
        REQUIRE (D);
        // Decoded levels draw exactly as the originals.
        std::vector<wf::Levels::Column> a, b;
        L.envelope (0, s.frames(), 777, -1, a); D->envelope (0, s.frames(), 777, -1, b);
        bool same = a.size() == b.size();
        for (size_t i = 0; same && i < a.size(); ++i) same = a[i].min == b[i].min && a[i].max == b[i].max;
        CHECK (same);
        // Every truncation (sampled for long entries), and extra bytes.
        int accepted = 0;
        const std::size_t stepLen = std::max<std::size_t> (1, good.size() / 3000);
        for (std::size_t n = 0; n < good.size(); n += stepLen) accepted += (bool) wf::Levels::decode (good.data(), n);
        auto longer = good; longer.push_back (0);
        accepted += (bool) wf::Levels::decode (longer.data(), longer.size());
        // Single-byte damage anywhere.
        for (int i = 0; i < 3000; ++i)
        {
            auto bad = good;
            bad[rng() % bad.size()] ^= (std::uint8_t) (1 + rng() % 255);
            accepted += (bool) wf::Levels::decode (bad.data(), bad.size());
        }
        // Random bytes.
        for (int i = 0; i < 500; ++i)
        {
            std::vector<std::uint8_t> junk (rng() % 4096);
            for (auto& x : junk) x = (std::uint8_t) rng();
            accepted += (bool) wf::Levels::decode (junk.data(), junk.size());
        }
        CHECK (accepted == 0);
        CHECK_FALSE (wf::Levels::decode (nullptr, 0));
    }
    // Entries with a correct checksum but impossible contents (a faulty or hostile writer).
    const auto L = build (reese());
    const auto good = L.encode();
    auto edit = [&] (std::size_t at, const void* v, std::size_t n) { auto b = good; std::memcpy (b.data() + at, v, n); resign (b); return b; };
    // Header layout: magic 4, version 1, frames 8 (at 5), rate 4 (13), channels 1 (17), source 1 (18),
    // full scale 4 (19), non-finite 8 (23), levels 1 (31), then level 0: block 8 (32), blocks 8 (40).
    const std::int64_t hugeBlocks = (std::int64_t) 1 << 61, zero64 = 0, three = 3;
    const std::int32_t zeroRate = 0;
    const std::uint8_t nine = 9, zero8 = 0, one8 = 1;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity(), half = 0.5f;
    const std::vector<std::vector<std::uint8_t>> hostile {
        edit (40, &hugeBlocks, 8),            // a block count whose byte size overflows
        edit (32, &three, 8),                 // finest block not a power of two
        edit (5, &zero64, 8),                 // no frames
        edit (13, &zeroRate, 4),              // no sample rate
        edit (17, &nine, 1),                  // too many channels
        edit (17, &zero8, 1),                 // no channels
        edit (18, &one8, 1),                  // fewer source channels than stored
        edit (19, &nan, 4), edit (19, &inf, 4), edit (19, &half, 4),   // full scale not a finite value >= 1
    };
    for (std::size_t i = 0; i < hostile.size(); ++i) { INFO ("hostile " << i); CHECK_FALSE (wf::Levels::decode (hostile[i].data(), hostile[i].size())); }
    {
        // A block whose minimum is above its maximum; a value of -32768; a coarse level that does not
        // merge the one below it.
        const std::size_t data0 = 48;
        const std::int16_t big = 30000, small = -30000, min16 = -32768;
        auto flip = good; std::memcpy (flip.data() + data0, &big, 2); std::memcpy (flip.data() + data0 + 2, &small, 2); resign (flip);
        CHECK_FALSE (wf::Levels::decode (flip.data(), flip.size()));
        auto lowest = good; std::memcpy (lowest.data() + data0, &min16, 2); resign (lowest);
        CHECK_FALSE (wf::Levels::decode (lowest.data(), lowest.size()));
        auto coarse = good;
        const std::size_t level1 = data0 + L.levels[0].data.size() * 2 + 16;   // after level 1's block size and count
        std::int16_t v = 0; std::memcpy (&v, coarse.data() + level1 + 2, 2); v = (std::int16_t) std::min (32767, v + 1);
        std::memcpy (coarse.data() + level1 + 2, &v, 2); resign (coarse);
        CHECK_FALSE (wf::Levels::decode (coarse.data(), coarse.size()));
    }
}

TEST_CASE ("The waveform service survives a damaged cache: bad entries are made again, a damaged file is set aside, read errors never stop it (SV-R40)", "[waveform][cache]")
{
    TempDir dir;
    const auto cache = dir.path / "waveforms.sqlite";
    const auto file = dir.path / "tone.wav";
    writeWav (file, sine (110, 0.5, 2.0, 44100, 2), 44100, 2);
    const auto r = req (file);
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (s.counters().diskWrites == 1);
    }
    // 1. An entry replaced by damaged bytes: rejected, removed, made again, written again.
    { auto raw = sv::db::Database::open (cache); raw->exec ("UPDATE waveforms SET data = x'53565746020000' || randomblob(500)"); }
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        const auto c = s.counters();
        CHECK (c.diskRejected == 1);
        CHECK (c.generations == 1);
        CHECK (c.diskWrites == 1);
        REQUIRE (s.find (r.key));
        CHECK (s.find (r.key)->frames == 88200);
    }
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (s.counters().diskHits == 1);                 // the rewritten entry is good
    }
    // 2. A table of another layout (an older or foreign file): replaced.
    { auto raw = sv::db::Database::open (cache); raw->exec ("DROP TABLE waveforms; CREATE TABLE waveforms (x INTEGER)"); }
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        CHECK_FALSE (s.counters().diskDisabled);
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (s.counters().diskWrites == 1);
    }
    // 3. A file that is not a database at all: set aside once, a new cache started.
    for (const char* sfx : { "", "-wal", "-shm" }) { std::error_code ec; fs::remove (fs::path (cache.string() + sfx), ec); }
    { std::ofstream (cache, std::ios::binary) << std::string (8192, 'x'); }
    {
        wf::Options o; o.diskCache = cache;
        wf::Service s (o, {});
        const auto c0 = s.counters();
        CHECK (c0.diskRebuilt == 1);
        CHECK_FALSE (c0.diskDisabled);
        CHECK (fs::exists (cache.string() + ".damaged"));
        s.request (r);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        CHECK (s.counters().diskWrites == 1);
    }
    // 4. The file failing while in use: the session continues from memory, nothing is lost.
    {
        std::atomic<int> faults { 1 };
        wf::Options o; o.diskCache = cache; o.diskFaultForTests = [&] { return faults.fetch_sub (1) > 0; };
        wf::Service s (o, {});
        auto r2 = r; r2.key += ":again";
        s.request (r2);
        REQUIRE (s.waitIdle (std::chrono::seconds (30)));
        const auto c = s.counters();
        CHECK (c.diskErrors == 1);
        CHECK (c.diskDisabled);
        CHECK (c.generations == 1);
        CHECK (s.find (r2.key));
    }
}

TEST_CASE ("Waveform failures are counted by reason; passing ones are tried again; short reads are drawn but not cached (SV-R39 failure investigation)", "[waveform][failures]")
{
    TempDir dir;
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    std::ifstream in (enc / "tone440.mp3", std::ios::binary);
    const std::string mp3 ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    std::ofstream (dir.path / "cut.mp3", std::ios::binary).write (mp3.data(), (std::streamsize) (mp3.size() / 40));
    std::ofstream (dir.path / "text.wav") << "not audio at all, just words in a file";
    std::ofstream (dir.path / "empty.wav", std::ios::binary);
    // A WAV that loses its second half after it was opened, as when a read fails part-way (a drive
    // going away): fewer frames than its header declared. (Windows does not let a file be cut while
    // it is open, so that part runs on macOS and Linux.)
#if defined(_WIN32)
    const bool shortRead = false;
#else
    const bool shortRead = true;
#endif
    writeWav (dir.path / "short.wav", sine (220, 0.5, 2.0, 44100, 1), 44100, 1);
    wf::Options o; o.diskCache = dir.path / "cache.sqlite"; o.retryTransientAfter = std::chrono::milliseconds (0);
    if (shortRead)
        o.beforeDecodeForTests = [&] (const wf::Request& r)
        { if (r.file.filename() == "short.wav") fs::resize_file (r.file, fs::file_size (r.file) / 2); };
    wf::Service s (o, {});
    const auto r0 = req (dir.path / "short.wav");
    for (const char* f : { "cut.mp3", "text.wav", "empty.wav" }) s.request (req (dir.path / f));
    if (shortRead) s.request (r0);
    wf::Request gone; gone.key = "gone"; gone.file = dir.path / "later.wav";
    s.request (gone);
    REQUIRE (s.waitIdle (std::chrono::seconds (30)));
    auto c = s.counters();
    CHECK (c.generationFailures == 4);
    CHECK (c.failuresByReason["not_available"] == 1);
    CHECK (c.failuresByReason.count ("other") == 0);
    std::int64_t sum = 0;
    for (auto& [k, n] : c.failuresByReason) sum += n;
    CHECK (sum == 4);
    // The short WAV is drawn, but not kept on disk (a read that fails part-way must not be cached).
    if (shortRead)
    {
        CHECK (c.generations == 1);
        CHECK (c.generationsIncomplete == 1);
        CHECK (c.diskWrites == 0);
        CHECK (s.find (r0.key));
    }
    // A file that was not there is tried again once it is; one that does not decode is not.
    writeWav (dir.path / "later.wav", sine (330, 0.5, 0.5, 44100, 1), 44100, 1);
    s.request (gone);
    s.request (req (dir.path / "text.wav"));
    REQUIRE (s.waitIdle (std::chrono::seconds (30)));
    c = s.counters();
    CHECK (c.retriesAfterFailure == 1);
    CHECK (s.find ("gone"));
    CHECK (c.generationFailures == 4);
}
