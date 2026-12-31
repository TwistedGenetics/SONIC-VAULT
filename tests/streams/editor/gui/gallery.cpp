// The editor's shared GUI components (D-34) and the variant A window (D-36, D-42) rendered at the size and
// with the data of the approved mockups (design/editor at 7bb705f), at 1x and 2x, for the side-by-side
// comparisons (tests/streams/editor/tools/gui_compare.py), plus functional checks of every control.
// The window's example recipe is the mockup's, written in recipe 1.0 and checked by the real renderer
// (checkRenderable), so what the window shows as refused is what renderer 0.3.0 refuses.
//
//   sv_editor_gui_gallery OUTDIR AMEN_WAV        (AMEN_WAV: design/editor/tools/gen_editor_data.py --wav)
//   sv_editor_gui_gallery --long SECONDS          (review 03: a long synthetic source, its checks and the
//                                                 message-thread times of opening and painting it)
//
// Exit status: 0 when every check passes, 1 otherwise (missing input is an error, never a pass).
#include "EditorGui.h"
#include "EditorWindowA.h"
#include "EditorBinding.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/dsp/ZeroCrossing.h"
#include "sv/render/Render.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <typeinfo>

using namespace sv::editor::gui;

namespace {

int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++failures;
}

bool save (juce::Component& c, const juce::File& dir, const std::string& name)
{
    bool ok = true;
    for (float scale : { 1.0f, 2.0f })
    {
        const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
        const auto file = dir.getChildFile (juce::String (name) + (scale == 1.0f ? "@1x.png" : "@2x.png"));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat png;
        ok = out.openedOk() && png.writeImageToStream (img, out) && ok;
    }
    std::printf ("wrote %s (%d x %d)\n", name.c_str(), c.getWidth(), c.getHeight());
    return ok;
}

// The search for the smallest layout fails on purpose at its last step: those faults are not printed.
bool silent = false;
bool quietly (const std::function<bool()>& f) { silent = true; const bool r = f(); silent = false; return r; }

// Visible components of a window, in window coordinates: clipping containers are replaced by what they hold
// (a viewport counts as one). Two that overlap, or one outside the window, are layout faults.
std::vector<std::pair<std::string, juce::Rectangle<int>>> overlaps (juce::Component& win)
{
    std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> leaves;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& parent)
    {
        for (auto* c : parent.getChildren())
        {
            if (! c->isVisible() || c->getWidth() <= 0 || c->getHeight() <= 0) continue;
            const auto r = win.getLocalArea (&parent, c->getBounds());
            bool self = true, children = true;
            c->getInterceptsMouseClicks (self, children);
            // a viewport counts as one, as documented above: what it holds is clipped to it and may be
            // scrolled partly out of it (L-4); until 14 December the walk went inside it
            if (dynamic_cast<juce::Viewport*> (c) != nullptr) leaves.push_back ({ c, r });
            else if (! self) walk (*c);   // a clipping container
            else leaves.push_back ({ c, r });
        }
    };
    walk (win);
    std::vector<std::pair<std::string, juce::Rectangle<int>>> faults;
    auto name = [] (juce::Component* c) { return std::string (typeid (*c).name()); };
    for (std::size_t i = 0; i < leaves.size(); ++i)
    {
        if (! win.getLocalBounds().contains (leaves[i].second)) faults.push_back ({ name (leaves[i].first) + " outside the window", leaves[i].second });
        for (std::size_t j = i + 1; j < leaves.size(); ++j)
            if (leaves[i].second.intersects (leaves[j].second))
                faults.push_back ({ name (leaves[i].first) + " overlaps " + name (leaves[j].first), leaves[i].second.getIntersection (leaves[j].second) });
    }
    if (! silent) for (const auto& [what, r] : faults) std::printf ("  layout fault: %s at %d,%d %dx%d\n", what.c_str(), r.getX(), r.getY(), r.getWidth(), r.getHeight());
    return faults;
}

juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    return { source, p, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false };
}

// ================================================================================ long sources (review 03)
// Stream A's review of the editor in the app (findings 1 and 2): opening hashed the whole source twice on
// the message thread, and every paint scanned every frame shown. A deterministic synthetic stereo source
// (a 110 Hz tone, noise and a burst every half second) at 44.1 kHz.
std::shared_ptr<const sv::render::SourcePcm> syntheticLong (double seconds)
{
    auto p = std::make_shared<sv::render::SourcePcm>();
    p->sampleRate = 44100;
    const auto n = (std::int64_t) std::llround (seconds * 44100);
    p->channels.assign (2, std::vector<float> ((std::size_t) n));
    std::uint32_t s = 12345;
    for (std::int64_t i = 0; i < n; ++i)
    {
        s = s * 1664525u + 1013904223u;
        const double t = (double) i / 44100.0;
        const float noise = ((float) (s >> 8) / 16777216.0f - 0.5f) * 0.05f;
        const float burst = (float) (std::exp (-std::fmod (t, 0.5) * 30.0) * (((s >> 5) & 1) != 0 ? 0.8 : -0.7));
        const float tone = (float) (0.2 * std::sin (2 * 3.14159265358979323846 * 110.0 * t));
        p->channels[0][(std::size_t) i] = tone + noise + 0.5f * burst;
        p->channels[1][(std::size_t) i] = -0.8f * tone + noise + 0.4f * burst;
    }
    return p;
}

double msSince (std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
}

/** Checks of a long source in the window (always); with `timings`, the message-thread times too, printed
    (median and minimum of 7 runs; a report, never a pass mark). */
void longSource (double seconds, bool timings)
{
    using W = EditorWindowA;
    using clock = std::chrono::steady_clock;
    auto pcm = syntheticLong (seconds);
    const auto frames = pcm->frames();
    auto t0 = clock::now();
    const auto decoded = sv::editor::EditorDocument::prepare (pcm);   // the decode worker's part
    const double prepareMs = msSince (t0);
    check (decoded.levels && decoded.levels->frames == frames && decoded.pcmHash == sv::render::pcmHash (*pcm),
           "long source: prepare() gives the PCM hash and the waveform levels (on the decode worker)");
    const auto B = decoded.levels->levels[0].blockFrames;

    auto content = [&] (bool withLevels)
    {
        W::Content c;
        c.sampleName = "Long_Source";
        c.sourceFile = "Long_Source.wav";
        c.pcm = pcm;
        if (withLevels) c.levels = decoded.levels;
        c.regionStart = 0;
        c.regionEnd = frames;
        c.viewFrom = 0;
        c.viewTo = (double) frames;
        c.position = "0:00.000";
        return c;
    };
    W win, plain;
    for (auto* w : { &win, &plain })
    {
        w->setDrawsTitleBar (false);
        w->setHostConnected (true);
        w->setSize (1680, 1050 - W::titleBarHeight);
    }
    win.setContent (content (true));
    plain.setContent (content (false));
    auto paint = [] (W& w) { auto img = w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f); return img.getWidth(); };
    paint (win);
    paint (plain);
    auto& wave = win.waveform();
    const int cols = wave.getWidth();
    std::printf ("long source: %.0f s stereo, %lld frames; levels' finest block %lld frames; waveform %d columns\n", seconds,
                 (long long) frames, (long long) B, cols);
    std::printf ("long source, zoomed out: samples read by a paint with levels: waveform %lld, overview %lld; without: waveform %lld, overview %lld\n",
                 (long long) wave.lastPaintSamplesRead(), (long long) win.overviewStrip().lastPaintSamplesRead(),
                 (long long) plain.waveform().lastPaintSamplesRead(), (long long) plain.overviewStrip().lastPaintSamplesRead());
    check (wave.drawsFromLevels (cols) && wave.lastPaintSamplesRead() == 0 && win.overviewStrip().lastPaintSamplesRead() == 0,
           "long source, zoomed out: a paint of the waveform and the overview reads no PCM sample (levels)");
    check (plain.waveform().lastPaintSamplesRead() >= 2 * frames && plain.overviewStrip().lastPaintSamplesRead() >= 2 * frames,
           "long source without levels: the same paint reads every frame of both channels twice (the cost before)");
    {
        // the levels' columns hold the PCM's: every sample inside, within one quantisation step of the samples
        // of the column widened by one finest block on each side
        const float step = decoded.levels->fullScale / 32767.0f;
        bool inside = true, tight = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int c = 0; c < cols; c += 7)
            {
                auto [lo, hi] = wave.columnRange (ch, c, cols);
                const double a = (double) frames * c / cols, b = (double) frames * (c + 1) / cols;
                const auto i0 = (std::int64_t) std::ceil (a), i1 = std::min (frames, (std::int64_t) std::ceil (b));
                float l = 1e9f, h = -1e9f, wl = 1e9f, wh = -1e9f;
                for (auto i = i0; i < i1; ++i) { l = std::min (l, pcm->channels[(std::size_t) ch][(std::size_t) i]); h = std::max (h, pcm->channels[(std::size_t) ch][(std::size_t) i]); }
                for (auto i = std::max<std::int64_t> (0, i0 - B); i < std::min (frames, i1 + B); ++i)
                {
                    wl = std::min (wl, pcm->channels[(std::size_t) ch][(std::size_t) i]);
                    wh = std::max (wh, pcm->channels[(std::size_t) ch][(std::size_t) i]);
                }
                inside = inside && lo <= l && hi >= h;
                tight = tight && lo >= wl - step && hi <= wh + step;
            }
        check (inside && tight, "long source: each column from the levels holds every sample of the column, within a quantisation step and one finest block");
    }
    // zoomed in past what the levels resolve: the view's own frames are read, at most columns x finest block per lane
    const double span = (double) cols * (double) B / 2;
    wave.setView ((double) frames / 3, (double) frames / 3 + span);
    plain.waveform().setView ((double) frames / 3, (double) frames / 3 + span);
    paint (win);
    std::printf ("long source, a view of %.0f frames (below the levels' detail): samples read %lld, bound %lld\n", span,
                 (long long) wave.lastPaintSamplesRead(), (long long) (2 * (std::int64_t) cols * B));
    check (! wave.drawsFromLevels (cols) && wave.lastPaintSamplesRead() <= 2 * (std::int64_t) cols * B + 4 && win.overviewStrip().lastPaintSamplesRead() == 0,
           "long source, zoomed in past the levels' detail: a paint reads only the frames shown (at most columns x finest block per lane)");
    if (! timings) return;

    auto median = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; };
    auto timePaints = [&] (W& w)
    {
        std::vector<double> t;
        for (int i = 0; i < 7; ++i) { const auto s = clock::now(); paint (w); t.push_back (msSince (s)); }
        return std::make_pair (median (t), *std::min_element (t.begin(), t.end()));
    };
    auto report = [] (const char* what, std::pair<double, double> before, std::pair<double, double> after)
    {
        std::printf ("timing: %-58s before %9.2f ms (min %9.2f)   after %9.2f ms (min %9.2f)\n", what, before.first, before.second, after.first, after.second);
    };
    // opening: before, the neutral recipe and the controller each hashed the source on the message thread
    std::vector<double> hashT, ctlBefore, ctlAfter;
    const auto neutral = sv::recipe::makeNeutral ({ "00000000-0000-7000-8000-000000000000", decoded.pcmHash, pcm->sampleRate, 2, frames });
    for (int i = 0; i < 7; ++i)
    {
        auto s = clock::now();
        const auto h = sv::render::pcmHash (*pcm);
        hashT.push_back (msSince (s));
        s = clock::now();
        { sv::editor::EditorController ctl (neutral, pcm); }
        ctlBefore.push_back (msSince (s) + hashT.back());   // + the neutral recipe's own pass, as open() did
        s = clock::now();
        { sv::editor::EditorController ctl (neutral, pcm, {}, h); }
        ctlAfter.push_back (msSince (s));
    }
    std::printf ("timing: decode worker's prepare() (hash + levels, not on the message thread): %.2f ms\n", prepareMs);
    report ("opening: message-thread passes over the source (2 hashes / 0)", { median (ctlBefore), *std::min_element (ctlBefore.begin(), ctlBefore.end()) },
            { median (ctlAfter), *std::min_element (ctlAfter.begin(), ctlAfter.end()) });
    win.waveform().setView (0, (double) frames);
    plain.waveform().setView (0, (double) frames);
    report ("window paint, zoomed out (1680 x 1014)", timePaints (plain), timePaints (win));
    const double mid = (double) frames / 16;
    win.waveform().setView ((double) frames / 3, (double) frames / 3 + mid);
    plain.waveform().setView ((double) frames / 3, (double) frames / 3 + mid);
    report ("window paint, a sixteenth of the source shown", timePaints (plain), timePaints (win));
    win.waveform().setView ((double) frames / 3, (double) frames / 3 + span);
    plain.waveform().setView ((double) frames / 3, (double) frames / 3 + span);
    report ("window paint, zoomed in past the levels' detail", timePaints (plain), timePaints (win));
}

} // namespace


int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc >= 3 && std::strcmp (argv[1], "--long") == 0)
    {
        check (Theme::loadFonts (juce::File (SV_SOURCE_DIR).getChildFile ("resources/fonts")), "DM Sans loaded from resources/fonts");
        longSource (std::atof (argv[2]), true);
        Theme::releaseFonts();
        std::printf ("%d check(s) failed\n", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc < 3) { std::fprintf (stderr, "usage: sv_editor_gui_gallery OUTDIR AMEN_WAV | --long SECONDS\n"); return 2; }
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.createDirectory();
    check (Theme::loadFonts (juce::File (SV_SOURCE_DIR).getChildFile ("resources/fonts")), "DM Sans loaded from resources/fonts");

    // ---- the break of mockup A (synthesised by design/editor/tools/gen_editor_data.py), read through C1
    auto reader = sv::audio::PcmReader::open (argv[2]);
    if (! reader) { std::fprintf (stderr, "cannot open %s: %s\n", argv[2], reader.error().message.c_str()); return 1; }
    auto read = sv::render::readAll (**reader);
    if (! read) { std::fprintf (stderr, "cannot read %s\n", argv[2]); return 1; }
    auto pcm = std::make_shared<const sv::render::SourcePcm> (std::move (read).value());
    check (pcm->frames() == 249035 && pcm->channels.size() == 2, "the mockup's break: 249,035 frames, stereo");
    if (pcm->frames() != 249035 || pcm->channels.size() != 2) { std::fprintf (stderr, "%s is not the mockup's break; the checks below index its two channels\n", argv[2]); return 1; }

    const std::int64_t rs = 62264, re = 186782;
    const std::vector<std::int64_t> sl { 62264, 70010, 77839, 89613, 97287, 101224, 108979, 120714, 124544, 132365, 140174, 151739, 159603, 163426, 171253, 179109 };
    const auto outLen = (std::int64_t) std::llround ((re - rs) * 170.0 / 174.0), fadeSrc = (std::int64_t) std::llround (2646.0 * (double) (re - rs) / (double) outLen);

    // ---- waveform (mockup A: 950 x 424)
    WaveformView wave;
    wave.setSize (950, 424);
    wave.setSource (pcm);
    wave.setView ((double) rs - 15000, (double) re + 12000);
    WaveformView::Marks m;
    m.region = std::make_pair (rs, re);
    m.loop = std::make_pair (sl[8], re);
    m.fadeOut = std::make_pair (re - fadeSrc, re);
    m.fadeOutLabel = "Fade out 60 ms";
    m.slices = sl;
    m.sliceEnd = re;
    m.selectedSlice = 6;
    m.playhead = 132900;
    m.bpm = 170;
    wave.setMarks (m);
    save (wave, out, "waveform");
    // functional: exact column ranges at any zoom, sample-accurate mapping, zoom to sample level
    {
        bool exact = true;
        const int cols = 1900;   // 2x
        for (int c = 0; c < cols; c += 37)
        {
            auto [lo, hi] = wave.columnRange (0, c, cols);
            const double a = wave.viewStart() + (wave.viewEnd() - wave.viewStart()) * c / cols, b = wave.viewStart() + (wave.viewEnd() - wave.viewStart()) * (c + 1) / cols;
            float l = 1e9f, h = -1e9f;
            for (auto i = (std::int64_t) std::ceil (a); (double) i < b; ++i)
                if (i >= 0 && i < pcm->frames()) { l = std::min (l, pcm->channels[0][(std::size_t) i]); h = std::max (h, pcm->channels[0][(std::size_t) i]); }
            if (l <= h) exact = exact && lo == l && hi == h;
        }
        check (exact, "waveform: every column's min and max equal a brute-force scan of the PCM");
        const double f = 132900.25;
        check (std::abs (wave.frameAtXExact (wave.xAtFrameExact (f)) - f) < 1e-6 && std::abs (wave.frameAtX (wave.xAtFrame (f)) - f) < 0.5,
               "waveform: frame <-> x mapping exact in double, within half a frame in float drawing coordinates");
        const float x0 = wave.xAtFrame (132900);
        for (int k = 0; k < 40; ++k) wave.zoomAround (132900, 0.5);
        check (std::abs (wave.xAtFrame (132900) - x0) < 1e-3f, "waveform: zoom keeps the frame under the pointer");
        check ((wave.viewEnd() - wave.viewStart()) <= 950 / 16.0 + 1e-9, "waveform: zooms in to 16 px per frame (one dot per frame)");
        save (wave, out, "waveform-sample-level");
        bool sampleExact = true;   // at sample level each column holds at most one frame: min == max == that frame
        for (int c = 0; c < 950; ++c)
        {
            auto [lo, hi] = wave.columnRange (1, c, 950);
            sampleExact = sampleExact && lo == hi;
        }
        check (sampleExact, "waveform: at sample level each column is exactly one frame's value");
        std::int64_t played = -1;
        wave.onPlayheadSet = [&] (std::int64_t p) { played = p; };
        wave.setView ((double) rs - 15000, (double) re + 12000);
        auto e = mouse (wave, { 500.f, 200.f });
        wave.mouseDown (e);
        wave.mouseUp (e);
        check (played == (std::int64_t) std::llround (wave.frameAtX (500.f)), "waveform: a click sets the playhead at that frame");
    }

    // ---- knob (mockup B, Pitch: 68.5 x 93, knob 50 px, gold, bipolar)
    Knob knob ("Semitones", Theme::colours().gold, true);
    knob.setSize (69, 93);
    knob.setKnobSize (50);
    knob.setValue (0.479);
    knob.formatValue = [] (double v) { const int st = (int) std::lround ((v - 0.5) * 48); return (st > 0 ? "+" : st < 0 ? "\xe2\x88\x92" : "") + std::to_string (std::abs (st)) + " st"; };
    save (knob, out, "knob");
    {
        double seen = -1;
        knob.onChange = [&] (double v) { seen = v; };
        auto down = mouse (knob, { 34.f, 25.f });
        knob.mouseDown (down);
        juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { 34.f, 5.f }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &knob, &knob,
                               juce::Time::getCurrentTime(), { 34.f, 25.f }, juce::Time::getCurrentTime(), 1, false);
        knob.mouseDrag (drag);
        check (seen > 0.479, "knob: dragging up raises the value and reports it");
        knob.mouseDoubleClick (down);
        check (knob.getValue() == 0.5, "knob: double-click resets to the default");
        knob.setValue (0.479);
    }

    // ---- module header (mockup A: 5a Pitch, 380 x 34, gold)
    ModuleHeader head ("5a", "Pitch", Theme::colours().gold);
    head.setSize (380, 34);
    save (head, out, "module-header");
    {
        StageState seen = StageState::on;
        head.onStateChange = [&] (StageState s) { seen = s; };
        auto e = mouse (head, head.powerDotBounds().getCentre());
        head.mouseUp (e);
        check (seen == StageState::bypassed && head.getState() == StageState::bypassed, "module header: the power dot bypasses the stage");
        save (head, out, "module-header-bypassed");
        head.mouseUp (e);
        check (head.getState() == StageState::on, "module header: and turns it back on");
        check (std::string (statusWord (StageState::off)) == "Off", "module header: status words On, Off, Bypassed");
    }

    // ---- segmented control (mockup A: Waveform | Spectrogram, 207.5 x 34) and chip (mockup B: warning)
    SegmentedControl seg ({ "Waveform", "Spectrogram" }, 0, Theme::colours().sel, SegmentedControl::Size::small);
    seg.setSize (208, 34);
    save (seg, out, "segmented");
    {
        int seen = -1;
        seg.onChange = [&] (int i) { seen = i; };
        auto e = mouse (seg, { 150.f, 17.f });
        seg.mouseDown (e);
        check (seen == 1 && seg.getSelected() == 1, "segmented control: a click selects the segment");
        seg.setSelected (0);
        std::printf ("segmented: preferred width %d (mockup 207.5)\n", seg.preferredWidth());
    }
    Chip chip ("Unsaved: 7 steps", Chip::Kind::warning);
    chip.setSize (143, 28);
    save (chip, out, "chip");
    std::printf ("chip: preferred width %d (mockup 143)\n", chip.preferredWidth());

    // ---- transport with position (mockup A: 264 x 42, position 51 px below)
    Transport tp;
    check (! tp.isPlaying() && ! tp.isLooping(), "transport: Play and Repeat start off: nothing is playing yet (SV-BETA-019, 021)");
    tp.setPlaying (true);   // the mockup shows a sample playing with Repeat on
    tp.setLooping (true);
    tp.setSize (264, 80);
    tp.setPosition ("0:01.565", "/ 0:02.759 \xc2\xb7 bar 2.1.3");
    save (tp, out, "transport");
    {
        bool loop = true, play = true;
        tp.onLoop = [&] (bool b) { loop = b; };
        tp.onPlay = [&] (bool b) { play = b; };
        tp.mouseUp (mouse (tp, { 52.f * 2 + 23, 21.f }));
        tp.mouseUp (mouse (tp, { 23.f, 21.f }));
        check (! loop && ! play && tp.isLooping() && tp.isPlaying(), "transport: a click asks the host for the other state and shows nothing until the host says it is so");
        tp.setLooping (loop);
        tp.setPlaying (play);
        check (! tp.isLooping() && ! tp.isPlaying(), "transport: the buttons show what the host set");
        play = false;
        tp.mouseUp (mouse (tp, { 23.f, 21.f }));
        check (play, "transport: the first click on Play after opening asks to play (not to stop)");
    }

    // ---- history (mockup A: 270 x 308) and saved versions (270 x 85)
    HistoryList hist;
    hist.setSize (270, 308);
    hist.setSteps ({ { "Opened version 3", "saved" }, { "Detect 16 slices", "sens. 62" }, { "Loop bar 3", "forward" }, { "Pitch +3 st", "repitch" },
                     { "Time 170 \xe2\x86\x92 174", "percussive" }, { "Add vintage sampler", "" }, { "Bypass compressor", "" },
                     { "Normalise \xe2\x88\x92" "0.3 dBFS", "" }, { "Fade out 60 ms", "now" }, { "Gain \xe2\x88\x92" "1.5 dB", "redo" } }, 8);
    save (hist, out, "history");
    {
        int seen = -1;
        hist.onStepClicked = [&] (int i) { seen = i; };
        auto e = mouse (hist, { 100.f, 33.f * 3 + 10 });
        hist.mouseUp (e);
        check (seen == 3, "history: clicking a step asks to go to it");
    }
    VersionList vers;
    vers.setSize (270, 85);
    vers.setVersions ({ { "v3", "1 Dec 18:42", "open" }, { "v2", "1 Dec 17:05", "compare" }, { "v1", "30 Nov 22:10", "compare" } }, 0);
    save (vers, out, "versions");
    {
        int seen = -1;
        vers.onVersionClicked = [&] (int i) { seen = i; };
        auto e = mouse (vers, { 100.f, 30.f * 2 + 5 });
        vers.mouseUp (e);
        check (seen == 2, "versions: clicking a version reports it");
    }

    // ---- WAV drag tile (mockup A: 270 x 68)
    WavTile tile ("Amen_174_Pitched.wav", "Drop on a sidebar collection");
    tile.setSize (270, 68);
    save (tile, out, "wav-tile");
    {
        bool asked = false;
        tile.fileToDrag = [&] () -> std::optional<juce::File> { asked = true; return std::nullopt; };
        auto a = mouse (tile, { 20.f, 20.f });
        tile.mouseDown (a);
        juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { 60.f, 40.f }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &tile, &tile,
                               juce::Time::getCurrentTime(), { 20.f, 20.f }, juce::Time::getCurrentTime(), 1, false);
        tile.mouseDrag (drag);
        check (asked && tile.dragStarted(), "WAV tile: a drag asks for the rendered file to drag out");
    }

    // ---- keyboard (mockup A: 652 x 54.5 keys, zone bar above) and MIDI input line (255 x 19.5)
    KeyboardView kb;
    kb.setSize (652, 55 + KeyboardView::zoneSpace);
    kb.setLayout ({ 41, 79, 60, std::make_pair (48, 72), true });
    kb.setNotesOn ({ 64 });
    save (kb, out, "keyboard");
    {
        int note = -1;
        kb.onNoteOn = [&] (int n, float) { note = n; };
        const float ww = 652.f / 23.f;   // 23 white keys from F1 (41) to G4 (79)
        auto e = mouse (kb, { ww * 11.5f, 60.f });   // the 12th white key from F1 is C3 = 60, low on the key
        kb.mouseDown (e);
        kb.mouseUp (e);
        check (note == 60, "keyboard: a click on C3 plays MIDI 60");
        check (KeyboardView::noteName (60, true) == "C3" && KeyboardView::noteName (60, false) == "C4", "keyboard: C3 = 60 and C4 = 60 names");
    }
    MidiInputLine midi;
    midi.setSize (256, 20);
    save (midi, out, "midi-line");

    // ================================================================================================ the window
    // the mockup's recipe in recipe 1.0. Percussive is not storable in 1.0 (P-9 proposes it for 1.1), so the
    // closest 1.0 request is written: bpm_sync 170 -> 174, transparent. The Filter row is an eq high-pass band
    // (tg.eq.biquad/1); the "filter" type (tg.svf/1) is not implemented.
    const std::string recipeJson = std::string (R"({"format":"tg.sonicvault.recipe","schema_version":"1.0.0",
      "engine":{"render_version":"0.3.0","algorithms":{"resampler":"r8brain.24/7.7"}},
      "source":{"sample_uuid":"7d1c3f0e-5b8a-5c47-9e21-0a6b4c2d8e10","audio_hash":")") + sv::render::pcmHash (*pcm) + R"(","sample_rate":44100,"channels":2,"frames":249035},
      "region":{"start_frame":62264,"end_frame":186782,"reverse":false,"dc_remove":false},
      "channels":{"mode":"preserve"},
      "pitch":{"root_note":{"midi":60,"source":"user"},"target_note":63,"transpose_semitones":3,"fine_cents":0,"mode":"repitch"},
      "time":{"mode":"bpm_sync","source_bpm":170.0,"target_bpm":174.0,"algorithm":"transparent","transient_preserve":true},
      "effects":[
        {"id":"1b7e2a40-3c55-5d6e-8f90-a1b2c3d4e5f6","type":"eq","bypass":false,"algorithm":"tg.eq.biquad/1","params":{"phase":"minimum","bands":[{"kind":"highpass","freq_hz":40.0,"gain_db":0.0,"q":0.7071}]}},
        {"id":"2c8f3b51-4d66-5e7f-9a01-b2c3d4e5f6a7","type":"vintage_sampler","bypass":false,"algorithm":"tg.eracrush/1","params":{"machine":"sp1200","drive":0.3,"mix":1.0}},
        {"id":"3d904c62-5e77-5f80-ab12-c3d4e5f6a7b8","type":"compressor","bypass":true,"algorithm":"tg.comp/1","params":{"threshold_db":-18.0,"ratio":4.0,"attack_ms":10.0,"release_ms":120.0,"knee_db":0.0,"makeup_db":0.0}}],
      "loop":{"enabled":true,"start_frame":124544,"end_frame":186782,"mode":"forward","crossfade_frames":0,"crossfade_curve":"linear"},
      "envelope":{"fade_in":{"frames":0,"curve":"linear"},"fade_out":{"frames":2646,"curve":"equal_power"},"amp":null},
      "level":{"gain_db":0.0,"normalise":{"mode":"peak","target":-0.3}}})";
    auto parsed = sv::recipe::parse (recipeJson);
    for (const auto& d : parsed.errors) std::printf ("recipe error: %s: %s\n", d.path.c_str(), d.message.c_str());
    check (parsed.ok(), "window: the mockup's example recipe parses (recipe 1.0)");
    if (! parsed.ok()) { std::printf ("%d check(s) failed\n", failures); return 1; }
    const auto refused = sv::render::checkRenderable (*parsed.recipe);
    for (const auto& e : refused) std::printf ("renderer 0.3.0 refuses: [%s] %s\n", e.code.c_str(), e.message.c_str());
    check (refused.size() == 2, "window: renderer 0.3.0 refuses exactly the two stages the mockup shows on (stage 5b, the vintage sampler)");

    const auto& C = Theme::colours();
    using W = EditorWindowA;
    W::Content wc;
    wc.sampleName = "Amen_174_Pitched";
    wc.sourceFile = "Amen_Break_Chopped_170.wav";
    wc.titleDetail = "(virtual sample, version 3)";
    {
        // the word length of the file read (its fmt chunk); the mockup's caption says 16-bit for its source
        juce::MemoryBlock mb;
        juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).loadFileAsData (mb);
        const auto* d = static_cast<const unsigned char*> (mb.getData());
        for (std::size_t i = 12; i + 24 <= mb.getSize(); ++i)
            if (std::memcmp (d + i, "fmt ", 4) == 0) { wc.sourceFormat = std::to_string (d[i + 22] | (d[i + 23] << 8)) + "-bit"; break; }
    }
    for (const auto& e : refused) wc.refusals.push_back (e.message);
    wc.history = { { "Opened version 3", "saved" }, { "Detect 16 slices", "sens. 62" }, { "Loop bar 3", "forward" }, { "Pitch +3 st", "repitch" },
                   { "Time 170 \xe2\x86\x92 174", "percussive" }, { "Add vintage sampler", "" }, { "Bypass compressor", "" },
                   { "Normalise \xe2\x88\x92" "0.3 dBFS", "" }, { "Fade out 60 ms", "now" }, { "Gain \xe2\x88\x92" "1.5 dB", "redo" } };
    wc.historyCurrent = 8;
    wc.versions = { { "v3", "1 Dec 18:42", "open" }, { "v2", "1 Dec 17:05", "compare" }, { "v1", "30 Nov 22:10", "compare" } };
    wc.recipeId = sv::recipe::recipeHash (*parsed.recipe);
    wc.renderKey = "none (does not render)";
    wc.dragFileName = "Amen_174_Pitched.wav";
    wc.pcm = pcm;
    wc.regionStart = rs;
    wc.regionEnd = re;
    wc.slices = sl;
    wc.selectedSlice = 6;
    wc.playingSlice = 9;
    wc.loop = std::make_pair (sl[8], re);
    wc.fadeOut = std::make_pair (re - fadeSrc, re);
    wc.fadeOutLabel = "Fade out 60 ms";
    wc.playhead = 132900;
    wc.sourceBpm = 170;
    wc.viewFrom = (double) rs - 15000;
    wc.viewTo = (double) re + 12000;
    wc.sensitivity = 62;
    wc.stagesBefore = { { "1", "Source", "verified, unchanged", C.sel, true, false, {} },
                        { "2", "Region", "62,264 \xe2\x80\x93 186,782 \xc2\xb7 bars 2\xe2\x80\x93" "3", C.sel, true, true, {} },
                        { "3", "DC removal", "\xe2\x80\x94", C.sel, false, true, W::reason ("dc") },
                        { "3b", "Channels", "stereo as recorded", C.sel, true, false, {} },
                        { "4", "Reverse", "\xe2\x80\x94", C.sel, false, true, {} } };
    wc.stagesAfter = { { "7", "Loop", "forward \xc2\xb7 bar 3 \xc2\xb7 no crossfade", C.amber, true, true, {} },
                       { "8", "Fades", "out 60 ms \xc2\xb7 2,646 fr \xc2\xb7 eq. power", C.coral, true, true, {} },
                       { "9", "Gain", "0.0 dB", C.waveTile, false, true, {} },
                       { "10", "Normalise", "peak \xe2\x88\x92" "0.3 dBFS", C.waveTile, true, true, {} } };
    wc.semitones = 3;
    wc.timeMode = 1;   // the mockup's Percussive: requested, refused
    wc.tempoFrom = 170;
    wc.tempoTo = 174;
    wc.effects = { { "Filter", "High-pass 40 Hz \xc2\xb7 12 dB/oct", C.violet, StageState::on, {} },
                   { "Vintage sampler", "SP-1200 style \xc2\xb7 12-bit \xc2\xb7 drive 0.30", C.coral, StageState::on, W::reason ("vintage") },
                   { "Compressor", "\xe2\x88\x92" "18 dB \xc2\xb7 4 : 1 \xc2\xb7 10 ms", C.sky, StageState::bypassed, W::reason ("compressor") } };
    // with A unavailable (the recipe does not render) the audition is the original: the position is in source time
    {
        const double t = (132900.0 - rs) / 44100.0, d = (double) (re - rs) / 44100.0;
        const int six = (int) std::floor (t * 170.0 / 60.0 * 4 + 1e-9);
        char pos[32], det[64];
        std::snprintf (pos, sizeof pos, "0:%06.3f", t);
        std::snprintf (det, sizeof det, "/ 0:%06.3f \xc2\xb7 bar %d.%d.%d", d, six / 16 + 1, (six / 4) % 4 + 1, six % 4 + 1);
        wc.position = pos;
        wc.positionDetail = det;
    }
    wc.keys = { 41, 79, 60, std::make_pair (48, 72), true, std::nullopt };
    wc.keysOn = { 64 };

    W win;
    win.setSize (1680, 1050);
    std::vector<W::Event> events;
    win.onEvent = [&] (const W::Event& e) { events.push_back (e); };
    win.setHostConnected (true);
    win.setContent (wc);
    win.transportView().setPosition (wc.position, wc.positionDetail);
    win.transportView().setPlaying (true);   // as the mockup draws it
    win.transportView().setLooping (true);
    save (win, out, "window");
    check (overlaps (win).empty(), "window: at 1680 x 1050 no two components overlap and none leaves the window");
    std::printf ("window: unavailable controls (%d):\n", (int) win.unavailable().size());
    for (const auto& [what, why] : win.unavailable()) std::printf ("  - %s: %s\n", what.c_str(), why.c_str());
    {
        auto has = [&] (const std::string& what) { for (const auto& u : win.unavailable()) if (u.first.find (what) != std::string::npos) return true; return false; };
        check (! has ("Spectrogram") && has ("Keep length") && has ("Keep formants") && has ("Transparent") && has ("Percussive") && has ("Tonal")
                   && ! has ("Classic Akai") && has ("5b Time stretch mode: Repitch") && has ("Vintage sampler") && has ("Compressor") && has ("DC removal") && has ("virtual samples")
                   && has ("Render to store") && has ("Export") && has ("A \xc2\xb7 Processed") && has ("WAV drag tile"),
               "window: every control without an engine feature is listed as unavailable, with its reason (the Spectrogram tab is built: S-6, 14 December; the Classic Akai style: D-67, 29 December)");
        bool reasons = true;
        for (const auto& u : win.unavailable()) reasons = reasons && ! u.second.empty();
        check (reasons, "window: no unavailable control is without a reason");
        check (win.segmented ("A \xc2\xb7 Processed")->getSelected() == 1, "window: the recipe does not render, so the audition is B (Original)");

        auto click = [&] (juce::Point<float> p) { auto e = mouse (win, p); win.mouseDown (e); win.mouseUp (e); };
        // slices
        events.clear();
        click (win.cellBounds (3).getCentre());
        check (win.content().selectedSlice == 3 && win.sampleView().getMarker() == sl[3] && ! events.empty() && events.back().name == "slice-select",
               "window: a slice cell selects the slice; the sample view follows it");
        click (win.cellBounds (6).getCentre());
        // undo and redo
        win.button ("Undo")->onClick();
        check (win.content().historyCurrent == 7 && win.button ("Undo")->getText() == "\xe2\x86\xb6 Undo Normalise", "window: Undo steps back and names the step it would undo next");
        win.button ("Redo")->onClick();
        check (win.content().historyCurrent == 8 && win.button ("Redo")->getText() == "\xe2\x86\xb7 Redo Gain", "window: Redo steps forward");
        // Save & Add (D-61) took the place of "Save as new variation": the section reports, the host acts
        {
            auto& add = win.saveAndAdd();
            int chosen = 0, saved = 0, cleared = 0, shownThere = 0, undone = 0;
            std::string typed;
            add.onChoose = [&] { ++chosen; };
            add.onSave = [&] { ++saved; };
            add.onClear = [&] { ++cleared; };
            add.onShow = [&] { ++shownThere; };
            add.onUndo = [&] { ++undone; };
            add.onName = [&] (const std::string& n) { typed = n; };
            auto press = [&] (juce::Component& c) { auto e = mouse (c, { c.getWidth() / 2.f, c.getHeight() / 2.f }); c.mouseDown (e); c.mouseUp (e); };
            add.setName ("Amen_174_Pitched 2");
            check (typed.empty() && add.name() == "Amen_174_Pitched 2" && add.saveButton().getText() == "Save as new sample" && ! add.clearButton().isVisible(),
                   "Save & Add: without a place the button says so; a name the host sets is not reported back");
            press (add.placeField());
            SaveAndAddSection::State st;
            st.place = SaveAndAddSection::Place { "Breaks", "Next Track", false, {} };
            st.note = "Makes a new, independent edited sample. The original and other versions stay as they are.";
            add.setState (st);
            check (add.saveButton().getText() == "Save & Add" && add.clearButton().isVisible() && ! add.showButton().isVisible(), "Save & Add: with a place the button is Save & Add, and the place can be cleared");
            save (win, out, "save-and-add");
            press (add.saveButton());
            press (add.clearButton());
            st.done = SaveAndAddSection::State::Done { "Saved \xe2\x80\x9c" "Amen_174_Pitched 2\xe2\x80\x9d in Next Track \xe2\x80\xba Breaks.", false, true, true };
            add.setState (st);
            save (win, out, "save-and-add-done");
            press (add.showButton());
            press (add.undoButton());
            check (chosen == 1 && saved == 1 && cleared == 1 && shownThere == 1 && undone == 1, "Save & Add: each control reports once: choose, save, clear, show, undo");
            check (overlaps (win).empty(), "Save & Add: no layout fault with the result shown");
            st.unavailable = "Nothing is edited yet, so there is nothing to save.";
            st.done.reset();
            add.setState (st);
            press (add.saveButton());
            check (saved == 1, "Save & Add: with nothing to save the button does nothing and says why");
            add.setState ({});
            add.onChoose = [&win] { win.openPlacePicker(); };
        }
        // the chooser of a place (D-62: the tree of Groups)
        {
            using P = DestinationPicker;
            using K = P::Row::Kind;
            auto& list = win.placePicker();
            auto node = [] (std::string name, int depth, std::int64_t id, std::string path, bool divider = false, bool open = true)
            {
                P::Row r { K::place, std::move (name), {}, id, {} };
                r.depth = depth; r.path = std::move (path); r.divider = divider; r.canAdd = true; r.open = open;
                return r;
            };
            list.rowsFor = [&node] (const std::string& s)
            {
                std::vector<P::Row> r;
                if (s.empty()) { r.push_back ({ K::heading, "Recently used", {}, 0, {} }); r.push_back ({ K::place, "Breaks", "Next Track", 7, {} }); r.back().path = "Next Track \xe2\x80\xba Breaks"; }
                r.push_back ({ K::heading, "Groups", {}, 0, {} });
                r.push_back (node ("Jungle Samples", 1, 5, "Jungle Samples", true));
                r.back().colour = Theme::colours().amber;
                r.push_back (node ("Breaks", 2, 6, "Jungle Samples \xe2\x80\xba Breaks", false, s.empty() ? false : true));
                for (int i = 0; i < 40; ++i)
                {
                    const auto name = "Folder " + std::to_string (i + 1);
                    if (! s.empty() && name.find (s) == std::string::npos) continue;
                    r.push_back (node (name, 3, 100 + i, "Jungle Samples \xe2\x80\xba Breaks \xe2\x80\xba " + name));
                    r.back().match = s.empty() ? 0 : 3;
                }
                r.push_back (node ("Pads", 2, 8, "Jungle Samples \xe2\x80\xba Pads"));
                if (s.empty())
                {
                    r.push_back ({ K::createDivider, "New divider with a folder\xe2\x80\xa6", {}, 0, {} });
                    r.push_back ({ K::section, "Collections", {}, -1, {} });
                    r.back().open = false;
                    r.push_back (node ("Best of 1994", 1, 300, "Best of 1994"));
                    r.back().canAdd = false;
                    return r;
                }
                r.push_back ({ K::heading, "Create", {}, 0, {} });
                r.push_back ({ K::create, "New folder \xe2\x80\x9c" + s + "\xe2\x80\x9d", "in Next Track", 5, {} });
                r.push_back ({ K::createDivider, "New divider with a folder\xe2\x80\xa6", {}, 0, {} });
                return r;
            };
            std::int64_t place = 0, parent = -1;
            std::vector<std::string> names;
            P::Choice now;
            list.current = [&] { return now; };
            list.onPlace = [&] (std::int64_t n, const std::string&, const std::string&) { place = n; };
            list.onCreate = [&] (std::int64_t p, std::vector<std::string> n) { parent = p; names = std::move (n); };
            auto at = [&] (const std::string& text, int depth) { for (int i = 0; i < (int) list.rows().size(); ++i) if (list.rows()[(std::size_t) i].text == text && list.rows()[(std::size_t) i].depth == depth) return i; return -1; };
            auto press = [&] (juce::Rectangle<int> r) { auto e = mouse (list, r.toFloat().getCentre()); list.mouseDown (e); list.mouseUp (e); };
            auto pressButton = [&] (juce::Component& c) { auto e = mouse (c, { c.getWidth() / 2.f, c.getHeight() / 2.f }); c.mouseDown (e); c.mouseUp (e); };
            auto type = [&] (const char* t) { list.searchField().setText (t, false); list.searchField().onTextChange(); };      // JUCE tells of it a moment later
            auto key = [&] (int code, juce::ModifierKeys m = {}) { list.keyPressed (juce::KeyPress (code, m, 0)); };
            win.openPlacePicker();
            save (win, out, "save-and-add-places");
            check (list.isVisible() && win.getLocalBounds().contains (list.getBounds()), "places: the list opens inside the window");
            check (at ("Folder 1", 3) < 0 && at ("Best of 1994", 1) < 0 && at ("Pads", 2) > at ("Breaks", 2) && list.chosenPath().empty() && ! list.selectButton().isAvailable(),
                   "places: closed folders and sections open closed; nothing is chosen yet, and the button waits");
            key (juce::KeyPress::escapeKey);
            check (! list.isVisible() && place == 0, "places: Escape closes it and chooses nothing");
            win.openPlacePicker();
            key (juce::KeyPress::downKey);
            key (juce::KeyPress::downKey);
            key (juce::KeyPress::downKey);
            check (list.chosenPath() == "Jungle Samples \xe2\x80\xba Breaks" && place == 0, "places: the arrow keys skip the headings and pass a divider; what they reach is highlighted, with its path");
            key (juce::KeyPress::rightKey);
            key (juce::KeyPress::rightKey);
            check (at ("Folder 1", 3) > 0 && list.chosenPath() == "Jungle Samples \xe2\x80\xba Breaks \xe2\x80\xba Folder 1", "places: the right arrow opens a folder, then goes into it");
            save (win, out, "save-and-add-places-open");
            key (juce::KeyPress::returnKey);
            check (place == 100 && ! list.isVisible(), "places: Return hands it over");
            win.openPlacePicker();
            check (at ("Folder 1", 3) < 0, "places: opened again it is as Groups has it");
            press (list.chevronBounds (at ("Breaks", 2)));
            list.scrollTo (at ("Folder 28", 3));
            press (list.rowBounds (at ("Folder 28", 3)));
            check (place == 100 && list.isVisible() && list.isChosen (list.rows()[(std::size_t) at ("Folder 28", 3)]), "places: a click highlights the row under it, scrolled, and hands nothing over yet");
            pressButton (list.selectButton());
            check (place == 127 && ! list.isVisible(), "places: \"Select destination\" does");
            now.node = 131;
            win.openPlacePicker();
            check (list.chosenPath().find ("Folder 32") != std::string::npos && list.listArea().contains (list.rowBounds (at ("Folder 32", 3))), "places: the present place is highlighted and in view, the way to it open");
            press (list.rowBounds (list.cursor() + 1));
            pressButton (list.cancelButton());
            check (place == 127 && ! list.isVisible(), "places: Cancel hands nothing over");
            now = {};
            win.openPlacePicker();
            press (list.plusBounds (at ("Pads", 2)));
            check (list.asksForName() && list.isVisible() && ! list.createButton().isAvailable(), "places: a new folder without a name asks for one");
            list.folderNameField().setText ("Edited", juce::sendNotificationSync);
            save (win, out, "save-and-add-new-folder");
            key (juce::KeyPress::returnKey);
            check (parent == -1 && list.isVisible() && at ("Edited", 3) == at ("Pads", 2) + 1 && list.chosenPath() == "Jungle Samples \xe2\x80\xba Pads \xe2\x80\xba Edited", "places: named, it is in the tree and highlighted, and handed over by nothing yet");
            key ('N', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
            list.folderNameField().setText ("Tops", juce::sendNotificationSync);
            key (juce::KeyPress::returnKey);
            check (at ("Tops", 4) == at ("Edited", 3) + 1, "places: a new folder in a new folder, with the keyboard");
            save (win, out, "save-and-add-planned");
            key (juce::KeyPress::returnKey);
            check (parent == 8 && names == std::vector<std::string> { "Edited", "Tops" } && ! list.isVisible(), "places: and both are asked for in that folder");
            now.parent = 8;
            now.names = names;
            win.openPlacePicker();
            check (list.chosenPath() == "Jungle Samples \xe2\x80\xba Pads \xe2\x80\xba Edited \xe2\x80\xba Tops", "places: what is planned is there when it is opened again");
            press (list.rowBounds (at ("Edited", 3)));
            pressButton (list.selectButton());
            check (names == std::vector<std::string> { "Edited" }, "places: the first of the two alone can be taken");
            now = {};
            win.openPlacePicker();
            type ("Rolling");
            list.choose ((int) list.rows().size() - 2);
            check (list.isVisible() && list.chosenPath().find ("Rolling") != std::string::npos, "places: what was typed is the new folder's name");
            pressButton (list.selectButton());
            check (parent == 5 && names == std::vector<std::string> { "Rolling" }, "places: and it is asked for in that divider");
            win.openPlacePicker();
            type ("Folder 28");
            check (list.chosenPath().find ("Folder 28") != std::string::npos, "places: what is found is highlighted");
            type ("");
            check (list.chosenPath().empty() && ! list.selectButton().isAvailable(), "places: only looked for, it is not chosen when the search is cleared");
            list.refuse = [] (std::int64_t, const std::vector<std::string>&) { return std::string ("A name cannot be longer than 200 characters."); };
            press (list.plusBounds (at ("Pads", 2)));
            list.folderNameField().setText ("Refused", juce::sendNotificationSync);
            key (juce::KeyPress::returnKey);
            check (list.asksForName() && names == std::vector<std::string> { "Rolling" }, "places: a name that is refused stays in its field, with the reason");
            save (win, out, "save-and-add-refused");
            list.refuse = {};
            key (juce::KeyPress::escapeKey);
            check (! list.asksForName() && list.isVisible() && at ("Refused", 3) < 0, "places: Escape there goes back to the list");
            for (int i = 0; i < (int) list.rows().size(); ++i) if (list.rows()[(std::size_t) i].kind == K::createDivider) { list.choose (i); break; }
            list.dividerNameField().setText ("Next Track", juce::sendNotificationSync);
            list.folderNameField().setText ("Breaks", juce::sendNotificationSync);
            key (juce::KeyPress::returnKey);
            key (juce::KeyPress::returnKey);
            check (parent == 0 && names == std::vector<std::string> { "Next Track", "Breaks" }, "places: the first divider and its folder can be asked for there");
            names.clear();
            win.openPlacePicker();
            list.askIn (5);
            list.folderNameField().setText ("Dropped", juce::sendNotificationSync);
            key (juce::KeyPress::returnKey);
            check (parent == 5 && names == std::vector<std::string> { "Dropped" } && ! list.isVisible(), "places: asked for by a drop on a divider, the name is enough");
            // D-63 (R06-06): Collections and Pack projects start closed; opened by the person they stay so, in every editor
            auto section = [&] { for (int i = 0; i < (int) list.rows().size(); ++i) if (list.rows()[(std::size_t) i].kind == K::section) return i; return -1; };
            now.node = 300;
            win.openPlacePicker();
            check (at ("Best of 1994", 1) > 0, "places: the section of the present place is open, so that the place is seen");
            key (juce::KeyPress::escapeKey);
            now = {};
            win.openPlacePicker();
            check (at ("Best of 1994", 1) < 0, "places: that was not the person's doing: the next time it is closed again");
            list.scrollTo (section());
            press (list.chevronBounds (section()));
            check (at ("Best of 1994", 1) > 0, "places: a click opens it");
            key (juce::KeyPress::escapeKey);
            win.openPlacePicker();
            check (at ("Best of 1994", 1) > 0 && at ("Folder 1", 3) < 0, "places: opened by the person it stays open; the folders are as Groups has them");
            key (juce::KeyPress::escapeKey);
            {
                DestinationPicker other;
                other.rowsFor = list.rowsFor;
                win.addAndMakeVisible (other);
                other.setBounds (0, 0, DestinationPicker::preferredWidth, DestinationPicker::preferredHeight);
                other.open();
                check (std::any_of (other.rows().begin(), other.rows().end(), [] (const P::Row& r) { return r.text == "Best of 1994"; }), "places: and in another editor too");
            }
            win.openPlacePicker();
            list.scrollTo (section());
            press (list.chevronBounds (section()));
            key (juce::KeyPress::escapeKey);
            win.openPlacePicker();
            check (at ("Best of 1994", 1) < 0, "places: closed by the person it stays closed");
            key (juce::KeyPress::escapeKey);
        }
        // the edited versions of the original, by name
        {
            auto vc = win.content();
            const auto before = vc;
            vc.variations = { { 11, "Amen_170_2bar_up2" }, { 12, "Amen_170_2bar_up5" } };
            for (int i = 0; i < 12; ++i) vc.variations.push_back ({ 20 + i, "Another edited version " + std::to_string (i + 1) });
            win.setContent (vc);
            save (win, out, "edited-versions");
            std::int64_t opened = 0;
            win.onOpenVariation = [&] (std::int64_t id) { opened = id; };
            click (win.variationBounds (1).getCentre());
            check (opened == 12 && win.variationBounds (0).getWidth() > 0 && win.variationBounds (13).isEmpty(), "edited versions: a click on a name opens it; those without room are behind \"and N more\"");
            check (overlaps (win).empty(), "edited versions: no layout fault with the line shown");
            win.setContent (before);
        }
        // refused and unavailable controls do nothing
        events.clear();
        click (win.modeBounds (1).getCentre());
        click (win.modeBounds (0).getCentre());
        check (win.content().timeMode == 1 && events.empty(), "window: unavailable time-stretch modes do nothing");
        auto e3 = mouse (win, win.stageBounds ("3").getCentre());
        win.mouseDown (e3); win.mouseUp (e3);
        check (! win.content().stagesBefore[2].on && events.empty(), "window: DC removal (proposed, unreviewed) cannot be switched on");
        auto fx = win.effectBounds (1);
        click ({ fx.getRight() - 30, fx.getCentreY() });
        check (win.content().effects[1].state == StageState::on && events.empty(), "window: the vintage sampler (refused) cannot be switched");
        auto renderButton = win.button ("Render to store");
        auto eb = mouse (*renderButton, { 10.f, 10.f });
        renderButton->mouseUp (eb);
        check (events.empty() && ! renderButton->isAvailable(), "window: Render to store is unavailable: the recipe does not render");
        // available controls work
        click (win.stageBounds ("4").getCentre());
        check (win.content().stagesBefore[4].on && ! events.empty() && events.back().name == "stage" && events.back().text == "4", "window: a stage row switches its stage (Reverse on)");
        click (win.stageBounds ("4").getCentre());
        fx = win.effectBounds (0);
        click ({ fx.getRight() - 30, fx.getCentreY() });
        check (win.content().effects[0].state == StageState::bypassed && events.back().name == "effect", "window: an effect's status bypasses it (Filter)");
        click ({ fx.getRight() - 30, fx.getCentreY() });
        click (win.modeBounds (5).getCentre());
        check (win.content().timeMode == 5 && events.back().name == "time-mode", "window: Off can be chosen in Time stretch");
        click (win.modeBounds (3).getCentre());                 // D-67: and Classic Akai, whose boxes then stand under the modes
        check (win.content().timeMode == 3 && events.back().name == "time-mode" && events.back().a == 3 && win.timeBody().isVisible() && ! win.toggle ("Transients")->isVisible()
                   && overlaps (win).empty(), "window: Classic Akai can be chosen; its boxes open in the module, on nothing else");
        check (win.timeBody().typeInto ("time-to", "160") && events.back().name == "time-set" && events.back().text == "to 160.0" && win.timeBody().press ("time-mode-2") && events.back().text == "mode 2.0",
               "window: its boxes and buttons report what was set");
        save (win, out, "akai");
        click (win.modeBounds (5).getCentre());
        check (win.content().timeMode == 5 && ! win.timeBody().isVisible(), "window: Off takes the boxes away");
        // the pitch value boxes drag
        {
            const auto b = win.pitchBoxBounds (0).getCentre();
            win.mouseDown (mouse (win, b));
            juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { b.x, b.y - 16 }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &win, &win,
                                   juce::Time::getCurrentTime(), b, juce::Time::getCurrentTime(), 1, false);
            win.mouseDrag (drag);
            win.mouseUp (drag);
            // two events, since D-59: every value of a drag is an edit, so that the sound playing follows the mouse, and value-drag 0 at
            // the end tells the host that the values between were one drag, one undo step. (EditorFixesSelfTest, "pitch:", checks that.)
            check (win.content().semitones == 5 && events.size() >= 2 && events[events.size() - 2].name == "pitch" && events.back().name == "value-drag" && events.back().a == 0, "window: dragging the Semitones box up changes the transpose (+2 st per 16 px)");
        }
        // collapse a module: the next module moves up by the body height
        const float before = win.modeBounds (0).getY();
        win.setCollapsed ("Pitch", true);
        check (std::abs ((before - win.modeBounds (0).getY()) - 140.5f) < 0.01f, "window: collapsing Pitch moves Time stretch up by the Pitch body (140.5 px)");
        win.setCollapsed ("Pitch", false);
        win.setCollapsed ("History", true);
        check (win.isCollapsed ("History"), "window: the History section collapses");
        win.setCollapsed ("History", false);
        // panel resizing at the left divider
        const int waveW = win.waveform().getWidth();
        {
            const juce::Point<float> d (299.f, 500.f);
            win.mouseDown (mouse (win, d));
            juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { 339.f, 500.f }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &win, &win,
                                   juce::Time::getCurrentTime(), d, juce::Time::getCurrentTime(), 1, false);
            win.mouseDrag (drag);
            win.mouseUp (drag);
        }
        check (win.panelSizes()[0] == 338 && win.waveform().getWidth() == waveW - 40, "window: dragging the left divider widens the left column; the waveform gives the space");
        win.setPanelSizes (298, 404, W::minimumDock);
        // lanes: Mid is one lane, (L + R) / 2
        win.segmented ("Stereo")->setSelected (1, true);
        check (win.waveform().getMarks().laneNames.size() == 1 && win.waveform().getMarks().laneNames[0] == "Mid", "window: the Mid lane shows one lane, named Mid");
        win.segmented ("Stereo")->setSelected (0, true);
        // zoom
        win.button ("1 : 1")->onClick();
        check (std::abs ((win.waveform().viewEnd() - win.waveform().viewStart()) - win.waveform().getWidth()) < 1e-9, "window: 1 : 1 samples shows one frame per pixel");
        win.button ("Fit")->onClick();
        check (win.waveform().viewStart() == 0 && win.waveform().viewEnd() == (double) pcm->frames(), "window: Fit shows the whole file");
        win.waveform().setView ((double) rs - 15000, (double) re + 12000);
        // region drag with Snap to zero crossings on: the new start is a zero crossing
        {
            auto& wv = win.waveform();
            const float sx = wv.xAtFrame ((double) rs);
            auto down = mouse (wv, { sx, 200.f });
            wv.mouseDown (down);
            juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { sx + 37.f, 200.f }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &wv, &wv,
                                   juce::Time::getCurrentTime(), { sx, 200.f }, juce::Time::getCurrentTime(), 1, false);
            wv.mouseDrag (drag);
            wv.mouseUp (drag);
            std::vector<const float*> ptr { pcm->channels[0].data(), pcm->channels[1].data() };
            const auto start = win.content().regionStart;
            check (start != rs && sv::dsp::isZeroCrossing ({ ptr.data(), 2, pcm->frames() }, start, sv::dsp::Slope::any)
                       && events.size() >= 2 && events[events.size() - 2].name == "region" && events.back().name == "region-done"
                       && win.content().slices.front() == start,
                   "window: dragging Start with Snap on lands on a zero crossing; the first slice follows; the drag's end is reported");
        }
        // the keyboard plays notes; Slices mode numbers the slice keys
        {
            auto& kb = win.keyboardView();
            const float ww = kb.getWidth() / 23.f;
            auto e = mouse (kb, { ww * 11.5f, kb.getHeight() - 10.f });
            kb.mouseDown (e); kb.mouseUp (e);
            check (events.size() >= 2 && events[events.size() - 2].name == "note-on" && events[events.size() - 2].a == 60, "window: a key plays its note (C3 = 60)");
            win.segmented ("Sample")->setSelected (1, true);
            check (kb.getLayout().slices && kb.getLayout().slices->second == (int) win.content().slices.size(), "window: Keys play Slices maps one key per slice");
            win.segmented ("Sample")->setSelected (0, true);
        }
        // P-11: the computer keyboard plays the same notes (A is the root's C; Z and X move it an octave);
        // a key's auto-repeat plays nothing more; a release, or the window losing focus, ends the note
        {
            bool down = true;
            win.keyIsDown = [&down] (int) { return down; };
            events.clear();
            win.keyPressed (juce::KeyPress ('d'));
            check (events.size() == 1 && events.back().name == "note-on" && events.back().a == 64 && events.back().b == 100
                       && win.content().keysOn == std::vector<int> { 64 },
                   "window: the computer keyboard's D plays E3 (MIDI 64): A is the root's C");
            win.keyPressed (juce::KeyPress ('d'));
            check (events.size() == 1, "window: a held key's auto-repeat plays nothing more");
            down = false;
            win.keyStateChanged (false);
            check (events.back().name == "note-off" && events.back().a == 64 && win.content().keysOn.empty(), "window: releasing the key reports note-off");
            win.keyPressed (juce::KeyPress ('x'));
            down = true;
            win.keyPressed (juce::KeyPress ('a'));
            check (events.back().name == "note-on" && events.back().a == 72 && win.qwertyBase() == 72, "window: X raises the computer keyboard an octave");
            win.focusLost (juce::Component::focusChangedDirectly);
            check (events.back().name == "note-off" && events.back().a == 72 && win.content().keysOn.empty(), "window: losing the focus releases a held key");
            win.keyPressed (juce::KeyPress ('z'));
            events.clear();
            win.keyPressed (juce::KeyPress ('d', juce::ModifierKeys::altModifier, 0));
            win.keyPressed (juce::KeyPress ('q'));
            check (win.qwertyBase() == 60 && events.empty(), "window: Z lowers it again; a key with Option, or outside the row, plays nothing");
            // every held key is lit (the integrated app plays them together); the information line names the
            // one pressed last of those still held, with its velocity
            std::set<int> downKeys;
            win.keyIsDown = [&downKeys] (int k) { return downKeys.count (k) > 0; };
            downKeys = { 'd', 'g' };
            win.keyPressed (juce::KeyPress ('d'));
            win.keyPressed (juce::KeyPress ('g'));
            const bool both = win.content().keysOn == std::vector<int> { 64, 67 } && win.keyboardView().notesOn() == std::vector<int> { 64, 67 };
            downKeys = { 'g' };
            win.keyStateChanged (false);
            check (both && win.content().keysOn == std::vector<int> { 67 } && win.keyboardView().notesOn() == std::vector<int> { 67 },
                   "window: two held keys are both lit; releasing one leaves the other lit");
            downKeys.clear();
            win.keyStateChanged (false);
            win.playNote (64, 30);
            win.playNote (67, 90);
            const bool last = win.content().keysOn.back() == 67 && win.content().playingVelocity == 90;
            win.releaseNote (67);
            check (last && win.content().keysOn == std::vector<int> { 64 } && win.content().playingVelocity == 30,
                   "window: the information line names the key pressed last of those held, with its own velocity");
            win.releaseNote (64);
            win.keyIsDown = [] (int k) { return juce::KeyPress::isKeyCurrentlyDown (k); };
        }
        // slice detection reruns on the PCM (tg.onset.flux/1) when the method or the sensitivity changes
        win.segmented ("Transients")->setSelected (2, true);
        check (events.back().name == "slices-detected" && win.content().slices.size() == 16, "window: Equal keeps the count and divides the region equally");
        win.segmented ("Transients")->setSelected (0, true);
        std::printf ("window: Transients at sensitivity %d finds %d slices (tg.onset.flux/1)\n", win.content().sensitivity, (int) win.content().slices.size());
        check (events.back().name == "slices-detected" && win.content().slices.size() >= 2, "window: Transients detects slices in the region from PCM");
        // the host's buttons report to the host
        events.clear();
        win.button ("Save")->onClick();
        check (! events.empty() && events.back().name == "save", "window: Save asks the host to save a version");
        W unhosted;
        unhosted.setSize (1680, 1050);
        unhosted.setContent (wc);
        check (! unhosted.button ("Save")->isAvailable() && unhosted.button ("Save")->unavailableReason() == W::reason ("host"),
               "window: without the app, Save is unavailable and says why");
    }
    // ================================================================================== the window inside the app (E-6)
    // In the app the system title bar is the mockup's title bar, so the window draws none of its own: below
    // it, the drawing must be the same pixels as the window with its title bar, moved up by 36 px.
    {
        W withBar, inApp;
        withBar.setSize (1680, 1050);
        inApp.setSize (1680, 1050 - W::titleBarHeight);
        inApp.setDrawsTitleBar (false);
        for (W* w : { &withBar, &inApp })
        {
            w->setHostConnected (true);
            w->setContent (wc);
            w->transportView().setPosition (wc.position, wc.positionDetail);
            w->transportView().setPlaying (true);   // as the mockup draws it
            w->transportView().setLooping (true);
        }
        const auto a = withBar.createComponentSnapshot (withBar.getLocalBounds(), true, 1.0f);
        const auto b = inApp.createComponentSnapshot (inApp.getLocalBounds(), true, 1.0f);
        // first written as exact equality; the first run (14 December) found 10 of 1,703,520 pixels 1 level
        // apart (antialiasing at positions 36 px apart rounds differently in float), so the check is: no
        // pixel more than 1 level apart in any channel, and at most 100 pixels apart at all (disclosed in
        // GUI-DEVIATIONS.md, I-1)
        bool sizes = a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight() + W::titleBarHeight;
        int apart = 0, worst = 0;
        for (int y = 0; sizes && y < b.getHeight(); ++y)
            for (int x = 0; x < b.getWidth(); ++x)
            {
                const auto p = a.getPixelAt (x, y + W::titleBarHeight), q = b.getPixelAt (x, y);
                const int dmax = std::max ({ std::abs ((int) p.getRed() - (int) q.getRed()), std::abs ((int) p.getGreen() - (int) q.getGreen()),
                                             std::abs ((int) p.getBlue() - (int) q.getBlue()), std::abs ((int) p.getAlpha() - (int) q.getAlpha()) });
                if (dmax > 0) ++apart;
                worst = std::max (worst, dmax);
            }
        std::printf ("in app: %d pixels differ from the window with its title bar, by at most %d level(s)\n", apart, worst);
        check (sizes && worst <= 1 && apart <= 100, "in app: without its own title bar the window is the same drawing, 36 px higher (1680 x 1014)");
        check (inApp.windowTitle() == "Sample Editor \xe2\x80\x94 Amen_174_Pitched (virtual sample, version 3)", "in app: the system title bar gets the window's title text");
        check (overlaps (inApp).empty(), "in app: no layout fault at 1680 x 1014");
        save (inApp, out, "window-in-app");
        W small;
        small.setDrawsTitleBar (false);
        small.setSize (W::minimumWidth, W::minimumHeight - W::titleBarHeight);
        small.setHostConnected (true);
        small.setContent (wc);
        check (overlaps (small).empty(), "in app: no layout fault at the minimum size without the title bar (1360 x 824)");
        // D-61: the smallest size inside the main window, measured. Every control visible, inside, on no other; the waveform at least
        // 120 px high, two steps of the history in view, the sample's name at least 90 px wide; in each slicing method, with the line
        // of edited versions, the window button and the result of a save shown.
        {
            W docked;
            docked.setDrawsTitleBar (false);
            docked.setHostConnected (true);
            docked.setPlacementButton ("Separate window", "The editor in a window of its own");
            auto dc = wc;
            dc.refusals.clear();
            dc.variations = { { 1, "Amen_170_2bar_up2" }, { 2, "Amen_170_2bar_up5" }, { 3, "Amen_170_2bar_up7" } };
            docked.setContent (dc);
            SaveAndAddSection::State st;
            st.place = SaveAndAddSection::Place { "Breaks", "Next Track", false, {} };
            st.done = SaveAndAddSection::State::Done { "Saved \xe2\x80\x9c" "Amen_170_2bar_up2\xe2\x80\x9d in Next Track \xe2\x80\xba Breaks.", false, true, true };
            docked.saveAndAdd().setState (st);
            auto fits = [&] (int w, int h, bool say)
            {
                docked.setSize (w, h);
                bool ok = docked.waveform().getHeight() >= 120 - 36 &&      // D-75, 3: the owner gave 36 px of it to the Peak and Output lines
                          docked.button ("Undo")->getX() - 62 - 14 - 39 - 14 >= 90
                          && docked.headerBounds ("Recipe versions").getY() - docked.headerBounds ("History").getBottom() >= 8 + 60 + 8;
                auto& method = *docked.segmented ("Transients");
                for (int m : { 1, 2, 0 }) { method.setSelected (m); docked.resized(); ok = ok && (say ? overlaps (docked).empty() : quietly ([&] { return overlaps (docked).empty(); })); }
                return ok;
            };
            int w = W::minimumWidth, h = W::minimumHeight;
            while (w > 900 && fits (w - 2, h, false)) w -= 2;
            const int smallestW = w;
            docked.setSize (smallestW - 2, h);
            std::printf ("docked: at %d wide: undo at x %d (the name needs %d), faults %s\n", smallestW - 2, docked.button ("Undo")->getX(), 62 + 14 + 39 + 14 + 90,
                         quietly ([&] { return overlaps (docked).empty(); }) ? "none" : "yes");
            while (h > 500 && fits (smallestW, h - 2, false)) h -= 2;
            std::printf ("docked: the smallest layout with every control is %d x %d; the app uses %d x %d\n", smallestW, h, W::dockedMinimumWidth, W::dockedMinimumHeight);
            check (fits (W::dockedMinimumWidth, W::dockedMinimumHeight, true), "docked: nothing is cut or on another control at the size the app docks at");
            check (smallestW <= W::dockedMinimumWidth && h <= W::dockedMinimumHeight, "docked: the app's smallest size is not below the measured one");
            save (docked, out, "docked-smallest");
            // D-77: a display that shows only 645 px of it (1024 x 768 with the menu bar and the Dock): all of it in that part, with none, one and both lines above the waveform
            for (const bool edited : { false, true })
                for (const bool source : { false, true })
                {
                    auto lc = dc;
                    if (! edited) lc.variations.clear();
                    docked.setContent (lc);
                    W::SourceActions a;
                    if (source) a.open = a.locate = a.reveal = a.storage = [] {};
                    docked.setSourceActions (a);
                    docked.seenForTests = 645;
                    docked.setSize (W::dockedMinimumWidth, W::dockedMinimumHeight - 32);
                    docked.resized();
                    bool ok = docked.waveform().getHeight() >= 60;
                    for (int m : { 1, 2, 0 }) { docked.segmented ("Transients")->setSelected (m); docked.resized(); ok = overlaps (docked).empty() && ok; }
                    for (auto* c : docked.getChildren()) ok = ok && (! c->isVisible() || c->getBounds().isEmpty() || c->getHeight() >= 700 || c->getBottom() <= 645);
                    const std::string what = std::string (edited ? "edited versions" : "no versions") + (source ? ", original's line" : "");
                    check (ok, ("docked: on a display that shows 645 px every control is in them, none on another (" + what + "), waveform " + std::to_string (docked.waveform().getHeight()) + " px").c_str());
                    save (docked, out, "seen-645-" + std::string (edited ? "versions" : "plain") + (source ? "-source" : ""));
                    docked.seenForTests = 0;
                }
        }
        // the macOS CI runner's screen gave the in-app editor 1360 x 792, below the minimum height (the window
        // cannot be made smaller than the screen): its layout is checked there too
        W runner;
        runner.setDrawsTitleBar (false);
        runner.setSize (W::minimumWidth, 792);
        runner.setHostConnected (true);
        runner.setContent (wc);
        const auto runnerFaults = overlaps (runner);
        check (runnerFaults.empty(), "in app: no layout fault at the macOS runner's 1360 x 792 (below the minimum height)");
        auto renders = wc;
        renders.refusals.clear();   // a recipe that renders: only the host can make Render to store unavailable
        inApp.setContent (renders);
        inApp.setHostUnavailable ("render", "not in this build");
        const bool off = ! inApp.button ("Render to store")->isAvailable() && inApp.button ("Render to store")->unavailableReason() == "not in this build";
        inApp.setHostUnavailable ("render", "");
        check (off && inApp.button ("Render to store")->isAvailable(), "in app: a host feature that is not there is unavailable with the host's reason, and available again without it");
        // S-7 (D-40): unavailable with the storage reason until a host that stores slices clears it; then
        // "Slices -> N" counts the slices without a virtual sample and reports N; none left: unavailable
        {
            auto* s7 = inApp.button ("Slices \xe2\x86\x92");
            const bool dimmed = s7 != nullptr && ! s7->isAvailable() && s7->unavailableReason().find ("D-40") != std::string::npos;
            std::vector<W::Event> got;
            inApp.onEvent = [&] (const W::Event& e) { got.push_back (e); };
            inApp.setHostUnavailable ("slices-to-virtual", "");
            auto three = renders;
            three.slicesToMake = 3;
            inApp.setContent (three);
            const bool open = s7->isAvailable() && s7->getText() == "Slices \xe2\x86\x92 3 virtual samples\xe2\x80\xa6";
            s7->onClick();
            const bool asked = got.size() == 1 && got[0].name == "slices-to-virtual" && got[0].a == 3;
            three.slicesToMake = 0;
            inApp.setContent (three);
            const bool none = ! s7->isAvailable() && ! s7->unavailableReason().empty() && s7->getText() == "Slices \xe2\x86\x92 0 virtual samples\xe2\x80\xa6";
            inApp.onEvent = nullptr;
            check (dimmed && open && asked && none,
                   "in app: Slices \xe2\x86\x92 N is unavailable until the host stores slices; then N counts the slices without a virtual sample, and none left is unavailable with the reason");
        }
        // S-6: the Spectrogram tab. Lanes from PCM in the waveform's place, under its view and marks; the side the
        // A/B choice selects; the lanes the lane control selects; the frequency axis at the design's largest ruler size
        {
            const auto& C = Theme::colours();
            auto& wv = inApp.waveform();
            auto* tabs = inApp.segmented ("Waveform");
            auto three = renders;
            three.slicesToMake = -1;
            three.audition = 1;   // B · Original
            inApp.setContent (three);
            inApp.segmented ("A \xc2\xb7 Processed")->setSelected (1, true);
            const bool available = tabs != nullptr && tabs->isAvailable (1);
            tabs->setSelected (1, true);
            const bool shown = inApp.showsSpectrogram() && wv.display() == WaveformView::Display::spectrogram;
            const auto* l0 = wv.spectrogramLane (0);
            const auto* l1 = wv.spectrogramLane (1);
            const auto r0 = wv.spectrogramRequest (0), r1 = wv.spectrogramRequest (1);
            check (available && shown && wv.spectrogramReady() && l0 && l1 && r0.channel == 0 && r1.channel == 1
                       && r0.viewStart == wv.viewStart() && r0.viewEnd == wv.viewEnd() && r0.columns == 1024 && wv.spectrogramSide().key.rfind ("original", 0) == 0,
                   "spectrogram: the tab is available and shows two lanes (L, R) of the original over the waveform's view, 1024 columns");
            bool lit = false;
            for (float d : l0->db) lit = lit || d > sv::editor::spectroFloorDb;
            check (lit, "spectrogram: the break's lanes are above the floor somewhere");
            // it follows the zoom and the scroll
            wv.zoomAround ((wv.viewStart() + wv.viewEnd()) / 2, 0.5);
            const auto z = wv.spectrogramRequest (0);
            const bool zoomed = z.viewStart == wv.viewStart() && z.viewEnd == wv.viewEnd() && wv.spectrogramReady() && wv.spectrogramLane (0)->viewStart == wv.viewStart();
            wv.setView (wv.viewStart() + 1000, wv.viewEnd() + 1000);
            check (zoomed && wv.spectrogramRequest (0).viewStart == wv.viewStart() && wv.spectrogramReady(), "spectrogram: it follows the waveform's zoom and scroll");
            save (inApp, out, "window-spectrogram");
            check (overlaps (inApp).empty(), "spectrogram: no layout fault with the tab shown");
            // the lane control: Mid is one lane of (L + R) / 2, L one lane of channel 0
            inApp.segmented ("Stereo")->setSelected (1, true);
            const bool mid = wv.spectrogramRequest (0).channel == -1 && wv.spectrogramLane (1) == nullptr && wv.spectrogramReady();
            inApp.segmented ("Stereo")->setSelected (2, true);
            const bool left = wv.spectrogramRequest (0).channel == 0 && wv.spectrogramReady();
            inApp.segmented ("Stereo")->setSelected (0, true);
            check (mid && left, "spectrogram: Mid shows one lane of (L + R) / 2, L one lane of the left channel");
            // A · Processed: asks the host for the render of this recipe; shows it once given, never another recipe's
            int asked = 0;
            inApp.onProcessedAudioWanted = [&asked] { ++asked; };
            inApp.segmented ("A \xc2\xb7 Processed")->setSelected (0, true);
            const bool waiting = asked >= 1 && wv.spectrogramSide().pcm == nullptr;
            inApp.setProcessedAudio (pcm, "another recipe", 0, pcm->frames(), 1.0, false);
            const bool refusedOther = wv.spectrogramSide().pcm == nullptr;
            inApp.setProcessedAudio (pcm, inApp.content().recipeId, 0, pcm->frames(), 1.0, false);
            const bool processed = wv.spectrogramSide().key.rfind ("processed", 0) == 0 && wv.spectrogramSide().pcm == pcm && wv.spectrogramReady();
            inApp.onProcessedAudioWanted = nullptr;
            check (waiting && refusedOther && processed,
                   "spectrogram: A \xc2\xb7 Processed asks the host for the current recipe's render and shows it; a render of another recipe is not shown");
            inApp.segmented ("A \xc2\xb7 Processed")->setSelected (1, true);
            tabs->setSelected (0, true);
            check (wv.display() == WaveformView::Display::waveform, "spectrogram: Waveform shows the waveform again");
            // the colour map: the floor is the well, the top the ink, and the luminance never falls as the level rises
            bool rising = true;
            float previous = -1;
            for (int d = -100; d <= 0; ++d)
            {
                const auto c = WaveformView::spectrogramColour ((float) d);
                const float y = 0.2126f * c.getFloatRed() + 0.7152f * c.getFloatGreen() + 0.0722f * c.getFloatBlue();
                rising = rising && y >= previous - 1e-4f;
                previous = y;
            }
            check (WaveformView::spectrogramColour (-200.0f) == C.well && WaveformView::spectrogramColour (sv::editor::spectroFloorDb) == C.well
                       && WaveformView::spectrogramColour (0.0f) == C.ink && rising,
                   "spectrogram: the colour map runs from the well (the floor) to the ink (0 dB), its luminance rising");
            // the axis: decades always, at 15 px (the design's largest ruler text), on the log scale
            const auto labels = WaveformView::spectrogramLabels (180.0f, 22050.0);
            bool decades = false;
            for (const auto& lb : labels) decades = decades || lb.second == "1 kHz";
            const float y1k = WaveformView::spectrogramY (1000.0, 20.0, 22050.0, 180.0f), y100 = WaveformView::spectrogramY (100.0, 20.0, 22050.0, 180.0f);
            check (decades && WaveformView::spectrogramLabelPx >= 15.0f && y1k < y100
                       && std::abs ((y100 - y1k) - 180.0f * (float) (std::log (10.0) / std::log (22050.0 / 20.0))) < 0.01f,
                   "spectrogram: the frequency axis is logarithmic and labelled at decades in 15 px text");
            // silence draws the floor colour: a silent source's lane, snapshot pixels away from the axis lines
            auto silent = std::make_shared<sv::render::SourcePcm>();
            silent->sampleRate = 44100;
            silent->channels.assign (1, std::vector<float> (44100, 0.0f));
            WaveformView quiet;
            quiet.setSize (600, 200);
            quiet.setSource (silent);
            sv::editor::SpectroSide side;
            side.pcm = silent;
            side.key = "original silent";
            quiet.setSpectrogramSide (side, { 0 });
            quiet.setDisplay (WaveformView::Display::spectrogram);
            const auto img = quiet.createComponentSnapshot (quiet.getLocalBounds(), true, 1.0f);
            const int yq = (int) WaveformView::spectrogramY (300.0, 20.0, 22050.0, 200.0f);
            bool floorEverywhere = true;
            for (int x = 10; x < 450; x += 7) floorEverywhere = floorEverywhere && img.getPixelAt (x, yq) == C.well;
            check (quiet.spectrogramReady() && floorEverywhere, "spectrogram: silence draws the floor colour (the well)");
        }
    }

    // ================================================================================== the window bound to the engine
    // EditorBinding applies the window's Events to an EditorController (EditSession, the renderer's checks) and
    // shows the engine's state: history, rows, refusals and the render key come from the engine, not from wc.
    {
        sv::editor::EditorController ctl (*parsed.recipe, pcm);
        ctl.setOpenedLabel ("Opened version 3");
        W bound;
        bound.setSize (1680, 1050);
        bound.setHostConnected (true);
        W::Content host = wc;   // the host's texts (name, file, versions, collections) and the view
        host.history.clear();
        host.slices.clear();
        host.selectedSlice = host.playingSlice = -1;
        bound.setContent (host);
        EditorBinding binding (bound, ctl);
        std::vector<W::Event> hostEvents;
        std::vector<std::string> refusedWhy;
        binding.onHostEvent = [&] (const W::Event& e) { hostEvents.push_back (e); };
        binding.onRefused = [&] (const std::vector<std::string>& why) { refusedWhy = why; bound.showRefusal (why); };   // as the app's host does (PB)
        auto click = [&] (juce::Point<float> p) { auto e = mouse (bound, p); bound.mouseDown (e); bound.mouseUp (e); };
        const auto& bc = bound.content();
        bound.transportView().setPosition (wc.position, wc.positionDetail);
        bound.transportView().setPlaying (true);   // as the mockup draws it
        bound.transportView().setLooping (true);
        save (bound, out, "window-bound");   // the engine's state of the mockup's recipe, before any edit
        check (bc.history.size() == 1 && bc.history[0].title == "Opened version 3" && bc.refusals.size() == 2 && bc.renderKey == "none (does not render)"
                   && bc.recipeId == sv::recipe::recipeHash (*parsed.recipe) && bc.regionStart == rs && bc.regionEnd == re && bc.semitones == 3,
               "bound: the window shows the engine's state (one history step, the renderer's two refusals, no render key, region, pitch)");
        check (bc.effects.size() == 3 && bc.effects[1].name == "Vintage sampler" && bc.effects[1].unavailable == W::reason ("vintage")
                   && bc.effects[2].state == StageState::bypassed && bc.stagesBefore[2].unavailable == W::reason ("dc"),
               "bound: effect and stage rows come from the recipe, with the window's reasons for what is refused");
        click (bound.modeBounds (5).getCentre());
        check (ctl.recipe().time.mode == sv::recipe::TimeMode::none && bc.refusals.size() == 1 && bc.history.size() == 2
                   && bc.history[1].title == "Time stretch off" && bc.historyCurrent == 1 && bc.timeMode == 5,
               "bound: Off in Time stretch removes the stretch from the recipe: one undo step, one refusal left");
        click (bound.stageBounds ("4").getCentre());
        check (ctl.recipe().region.reverse && bc.stagesBefore[4].on && bc.history.back().title == "Reverse", "bound: the Reverse row reverses the recipe");
        bound.button ("Undo")->onClick();
        check (! ctl.recipe().region.reverse && ! bc.stagesBefore[4].on && bc.historyCurrent == 1 && bc.history.back().detail == "redo",
               "bound: Undo restores the recipe and the row; the undone step is shown as redo");
        bound.button ("Redo")->onClick();
        check (ctl.recipe().region.reverse && bc.historyCurrent == 2, "bound: Redo applies it again");
        click (bound.stageBounds ("4").getCentre());
        // a drag of Start is one undo step, wherever it passes
        {
            const auto depth = ctl.session().undoDepth();
            auto& wv = bound.waveform();
            const float sx = wv.xAtFrame ((double) rs);
            wv.mouseDown (mouse (wv, { sx, 200.f }));
            for (float dx : { 12.f, 25.f, 37.f })
            {
                juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { sx + dx, 200.f }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &wv, &wv,
                                       juce::Time::getCurrentTime(), { sx, 200.f }, juce::Time::getCurrentTime(), 1, false);
                wv.mouseDrag (drag);
            }
            wv.mouseUp (mouse (wv, { sx + 37.f, 200.f }));
            check (ctl.session().undoDepth() == depth + 1 && ctl.recipe().region.startFrame == bc.regionStart && bc.regionStart > rs
                       && bc.history.back().title.rfind ("Region ", 0) == 0,
                   "bound: a drag of Start is one undo step in the recipe, ending where the drag ended");
        }
        // the pitch box drag transposes the recipe
        {
            const auto b = bound.pitchBoxBounds (0).getCentre();
            bound.mouseDown (mouse (bound, b));
            juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { b.x, b.y - 16 }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &bound, &bound,
                                   juce::Time::getCurrentTime(), b, juce::Time::getCurrentTime(), 1, false);
            bound.mouseDrag (drag);
            bound.mouseUp (drag);
            check (ctl.recipe().pitch.transposeSemitones == 5 && bc.semitones == 5 && bc.history.back().title == "Pitch +5 st",
                   "bound: dragging the Semitones box transposes the recipe (+5 st)");
        }
        // Transients detects slices; they become the session's slices (virtual slices)
        bound.segmented ("Transients")->setSelected (2, true);   // Equal with one slice: nothing to change
        bound.segmented ("Transients")->setSelected (0, true);
        check (bc.slices.size() >= 2 && ctl.session().slices().size() + 1 == bc.slices.size() && ctl.session().sliceRecipes().size() == bc.slices.size(),
               "bound: detected slices are the session's slices, one recipe per slice");
        // a refused stage cannot be switched on; host commands go to the host and leave the recipe alone
        const auto hash = ctl.session().recipeHash();
        auto fx = bound.effectBounds (1);
        click ({ fx.getRight() - 30, fx.getCentreY() });
        check (ctl.session().recipeHash() == hash && bc.effects[1].state == StageState::on, "bound: the refused vintage sampler cannot be switched");
        hostEvents.clear();
        bound.button ("Save")->onClick();
        check (hostEvents.size() == 1 && hostEvents[0].name == "save" && ctl.session().recipeHash() == hash, "bound: Save goes to the host; the recipe is unchanged");
        check (overlaps (bound).empty(), "bound: no layout fault after the edits");

        // ---- PB: the parameter bodies set fades, gain, the equaliser's bands and stereo width in the recipe
        {
            auto& body = bound.parameterBody();
            const auto& r = ctl.recipe();
            auto text = [&] (const std::string& id) { const auto* c = body.cell (id); return c != nullptr && c->format ? c->format (c->value) : std::string(); };
            auto rowValue = [&] (const std::string& n) { for (const auto& st : bc.stagesAfter) if (st.number == n) return st.value; return std::string(); };
            const float fxStep = bound.effectBounds (1).getY() - bound.effectBounds (0).getY();   // the effects' spacing (47 px); the rack may scroll
            // a click on the Fades row's value opens its body under the row; the rack keeps it in view
            auto row8 = bound.stageBounds ("8");
            hostEvents.clear();
            const auto depth0 = ctl.session().undoDepth();
            click ({ row8.getX() + 120, row8.getCentreY() });
            row8 = bound.stageBounds ("8");
            const auto pb = bound.parameterBounds();
            check (bound.parametersOpen() == "8" && body.isVisible() && std::abs (pb.getY() - (row8.getBottom() + 4)) < 0.01f && pb.getHeight() > 150
                       && pb.getBottom() <= (float) bound.getHeight() && ctl.session().undoDepth() == depth0 && hostEvents.empty(),
                   "params: a click on the Fades row opens its body under the row, in view; opening changes nothing");
            check (text ("fade-out") == "60 ms" && body.cell ("fade-out")->label == "Fade out \xc2\xb7 2,646 fr" && text ("fade-in") == "0 ms"
                       && body.cell ("curve-out-1")->selected && ! body.cell ("tension-out")->unavailable.empty(),
                   "params: the Fades body shows the engine's values (fade-out 60 ms = 2,646 fr, equal power; Tension unavailable for it)");
            save (bound, out, "window-params-fades");
            check (overlaps (bound).empty(), "params: no layout fault with the Fades body open");
            // a length typed in ms: one undo step, the row and the waveform follow; Undo restores
            bound.typeParameter ("fade-out", "150 ms");
            const auto shown = bound.waveform().getMarks().fadeOut;
            const auto expectedSpan = ctl.view().fadeOut;
            check (r.envelope.fadeOut.frames == 6615 && r.envelope.fadeOut.curve == sv::recipe::Curve::equalPower && ctl.session().undoDepth() == depth0 + 1
                       && bc.history.back().title == "Fade out 150 ms" && rowValue ("8") == "out 150 ms \xc2\xb7 6,615 fr \xc2\xb7 eq. power"
                       && shown && expectedSpan && *shown == *expectedSpan && text ("fade-out") == "150 ms",
                   "params: \"150 ms\" typed into Fade out sets 6,615 output frames: one undo step; the row, the body and the waveform's fade follow");
            bound.button ("Undo")->onClick();
            check (r.envelope.fadeOut.frames == 2646 && text ("fade-out") == "60 ms" && bound.parametersOpen() == "8", "params: Undo restores the fade; the body stays open with it");
            bound.button ("Redo")->onClick();
            // a curve icon, then the tension it makes available
            body.press ("curve-out-3");
            const bool curve = r.envelope.fadeOut.curve == sv::recipe::Curve::exponential && body.cell ("curve-out-3")->selected
                               && body.cell ("tension-out")->unavailable.empty() && bc.history.back().title == "Fade out curve";
            bound.typeParameter ("tension-out", "0.4");
            check (curve && r.envelope.fadeOut.shape == 0.4 && text ("tension-out") == "+0.40" && bc.history.back().title == "Fade out tension",
                   "params: the Exponential icon sets the curve and makes Tension available; 0.4 typed sets it (one step each)");
            // a drag of the Fade in box: one value on release, one undo step
            {
                const auto depth = ctl.session().undoDepth();
                const auto b = body.cell ("fade-in")->bounds.getCentre();
                body.mouseDown (mouse (body, b));
                for (float dy : { -10.f, -25.f, -40.f })
                {
                    juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { b.x, b.y + dy }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &body, &body,
                                           juce::Time::getCurrentTime(), b, juce::Time::getCurrentTime(), 1, false);
                    body.mouseDrag (drag);
                }
                // Changed on 23 December 2026 (D-59, SV-BETA-002): this check had asked for the opposite, that nothing is set until the mouse
                // is let go. That was the fault: the box moved and the sound did not. Each value is set as it is reached, in one undo step.
                const bool followed = ctl.session().undoDepth() == depth + 1 && r.envelope.fadeIn.frames == 4410 && text ("fade-in") == "100 ms";
                juce::MouseEvent up (juce::Desktop::getInstance().getMainMouseSource(), { b.x, b.y - 40 }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &body, &body,
                                     juce::Time::getCurrentTime(), b, juce::Time::getCurrentTime(), 1, true);
                body.mouseUp (up);
                check (followed && r.envelope.fadeIn.frames == 4410 && ctl.session().undoDepth() == depth + 1 && bc.history.back().title == "Fade in 100 ms"
                           && bound.waveform().getMarks().fadeIn.has_value(),
                       "params: dragging Fade in up 40 px sets 4,410 frames while the mouse is still down, and is one undo step; the waveform shows the fade-in");
            }
            // a refused value: the renderer's reason over the waveform, nothing changed
            {
                const auto hash = ctl.session().recipeHash();
                bound.typeParameter ("fade-out", "100 s");
                const bool reason = bound.refusalShown().find ("is longer than the sound") != std::string::npos && ! refusedWhy.empty();
                save (bound, out, "window-params-refused");
                juce::Image img = bound.createComponentSnapshot (bound.getLocalBounds(), true, 1.0f);
                const auto g = bound.waveform().getBoundsInParent();
                const bool painted = img.getPixelAt (g.getX() + 20, g.getY() + 44) == C.warnBg;   // inside the banner, left of its text
                check (reason && painted && ctl.session().recipeHash() == hash && text ("fade-out") == "150 ms",
                       "params: a fade longer than the output is refused with the renderer's reason, shown over the waveform in the warning colours; nothing changes");
                bound.typeParameter ("fade-out", "loud");
                check (bound.refusalShown() == "\"loud\" is not a length (ms, s or fr)" && ctl.session().recipeHash() == hash,
                       "params: text that is not a length is refused in the window, with its reason; nothing is sent");
                bound.typeParameter ("fade-out", "2646 fr");
                check (bound.refusalShown().empty() && r.envelope.fadeOut.frames == 2646, "params: a length in frames is set; the next change of the recipe clears the refusal");
            }
            // the Gain row: its body, a drag and a typed value; the status still switches it
            row8 = bound.stageBounds ("8");
            click ({ row8.getX() + 120, row8.getCentreY() });   // the Fades body closes
            const bool closed = bound.parametersOpen().empty() && ! body.isVisible();
            auto row9 = bound.stageBounds ("9");
            click ({ row9.getX() + 120, row9.getCentreY() });
            {
                const auto depth = ctl.session().undoDepth();
                const auto b = body.cell ("gain") != nullptr ? body.cell ("gain")->bounds.getCentre() : juce::Point<float>();
                body.mouseDown (mouse (body, b));
                juce::MouseEvent drag (juce::Desktop::getInstance().getMainMouseSource(), { b.x, b.y - 30 }, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &body, &body,
                                       juce::Time::getCurrentTime(), b, juce::Time::getCurrentTime(), 1, false);
                body.mouseDrag (drag);
                body.mouseUp (drag);
                check (closed && bound.parametersOpen() == "9" && r.level.gainDb == 3.0 && ctl.session().undoDepth() == depth + 1 && bc.history.back().title == "Gain +3.0 dB"
                           && rowValue ("9") == "+3.0 dB",
                       "params: a second click closes the Fades body; the Gain body's box dragged up 30 px sets +3.0 dB (0.1 dB a pixel): one undo step");
            }
            bound.typeParameter ("gain", "\xe2\x88\x92" "4.5 dB");
            check (r.level.gainDb == -4.5 && text ("gain") == "\xe2\x88\x92" "4.5 dB" && bc.history.back().title == "Gain \xe2\x88\x92" "4.5 dB",
                   "params: \"\xe2\x88\x92" "4.5 dB\" typed sets the gain (the window's minus sign is read)");
            row9 = bound.stageBounds ("9");
            click ({ row9.getRight() - 30, row9.getCentreY() });
            check (r.level.gainDb == 0 && bound.parametersOpen() == "9" && text ("gain") == "0.0 dB", "params: the Gain row's status still switches the gain off");
            click ({ row9.getRight() - 30, row9.getCentreY() });
            check (r.level.gainDb == -4.5, "params: and on again, back to the value set");
            bound.typeParameter ("gain", "60");
            check (r.level.gainDb == -4.5 && bound.refusalShown().find ("/level/gain_db") != std::string::npos,
                   "params: a gain beyond the schema's +48 dB is refused by validation, with its reason in the window");
            // the equaliser (the mockup's Filter: one high-pass band): its body under the effect
            bound.openParameters ("");
            auto fx0 = bound.effectBounds (0);
            click ({ fx0.getX() + 80, fx0.getCentreY() });
            const auto fxBody = bound.parameterBounds();
            check (bound.parametersOpen() == "fx0" && std::abs (fxBody.getY() - (fx0.getBottom() + 5)) < 0.01f
                       && std::abs (bound.effectBounds (1).getY() - bound.effectBounds (0).getY() - (fxStep + fxBody.getHeight() + 5)) < 0.01f
                       && body.cell ("band-0-kind")->text == "High-pass \xe2\x96\xbe" && text ("band-0-freq") == "40 Hz" && ! body.cell ("band-0-gain")->unavailable.empty()
                       && text ("band-0-q") == "Q 0.71",
                   "params: a click on the Filter opens its band under it (the next effects move down): High-pass, 40 Hz, no gain, Q 0.71");
            bound.typeParameter ("band-0-freq", "80 Hz");
            const bool freq = std::get<sv::recipe::EqParams> (r.effects[0].params).bands[0].freqHz == 80 && bc.history.back().title == "Filter band 1";
            body.press ("band-add");
            bound.typeParameter ("band-1-gain", "+6");
            bound.typeParameter ("band-1-freq", "2.5k");
            bound.typeParameter ("band-1-q", "Q 1.4");
            bound.typeParameter ("band-1-kind", "high shelf");
            auto bandsNow = [&] { return std::get<sv::recipe::EqParams> (ctl.recipe().effects[0].params).bands; };
            auto bands = bandsNow();
            check (freq && bands.size() == 2 && bands[1] == sv::recipe::EqBand { sv::recipe::EqBandKind::highShelf, 2500, 6, 1.4 } && bc.effects[0].name == "Equaliser"
                       && text ("band-1-freq") == "2.50 kHz",
                   "params: 80 Hz typed moves the high-pass; + Add band adds a peak at 1 kHz; its gain, frequency (2.5k), Q and kind (high shelf) are set");
            bound.typeParameter ("band-1-freq", "22.05 kHz");
            bands = bandsNow();
            check (bands[1].freqHz == 2500 && bound.refusalShown().find ("Nyquist") != std::string::npos,
                   "params: a band at half the sample rate is refused with the renderer's reason");
            body.press ("band-1-remove");
            check (bandsNow().size() == 1 && bc.effects[0].name == "Filter" && body.cell ("band-1-kind") == nullptr, "params: \xe2\x88\x92 removes the band");
            // stereo width: added from the Effects menu (as its choice does), its body opens
            bound.onEvent ({ "effect-add", 0, 0, "Stereo width" });
            bound.openParameters ("fx3");
            bound.typeParameter ("width", "150 %");
            check (bound.parametersOpen() == "fx3" && std::get<sv::recipe::StereoWidthParams> (r.effects[3].params).width == 1.5 && text ("width") == "150 %"
                       && bc.effects[3].detail == "150 %" && bc.history.back().title == "Stereo width 150 %",
                   "params: the stereo width's body sets 150 % (width 1.5)");
            check (overlaps (bound).empty(), "params: no layout fault with an effect's body open");
            // the vintage sampler (tg.vintage/1): added from the Effects menu (as its choice does); its body sets the style, drive and mix
            bound.onEvent ({ "effect-add", 0, 0, "Vintage sampler" });
            bound.openParameters ("fx4");
            const bool added = bound.parametersOpen() == "fx4" && bc.effects.size() == 5 && bc.effects[4].unavailable.empty()
                               && body.cell ("vintage-style") != nullptr && body.cell ("vintage-style")->text == "SP-1200 style \xe2\x96\xbe"
                               && text ("vintage-drive") == "0.00" && text ("vintage-mix") == "100 %";
            bound.typeParameter ("vintage-style", "MPC60 style");
            bound.typeParameter ("vintage-drive", "0.3");
            bound.typeParameter ("vintage-mix", "70");
            const auto& vs = std::get<sv::recipe::VintageSamplerParams> (ctl.recipe().effects[4].params);
            check (added && vs == sv::recipe::VintageSamplerParams { sv::recipe::SamplerMachine::mpc60, 0.3, 0.7 } && ctl.recipe().effects[4].algorithm == "tg.vintage/1"
                       && bc.effects[4].detail == "MPC60 style \xc2\xb7 drive 0.30 \xc2\xb7 mix 70 %" && bc.history.back().title == "Vintage sampler mix 70 %",
                   "params: a vintage sampler added from the menu is the SP-1200 style (tg.vintage/1); its body sets the MPC60 style, drive 0.30 and mix 70 %");
            bound.typeParameter ("vintage-style", "s950");
            check (std::get<sv::recipe::VintageSamplerParams> (ctl.recipe().effects[4].params).machine == sv::recipe::SamplerMachine::mpc60
                       && bound.refusalShown().find ("the S950 style") != std::string::npos,
                   "params: the S950 style is refused with the renderer's reason (its rate needs a decision)");
            check (bc.effects[1].unavailable == W::reason ("vintage") && ! bc.effects[1].editable,
                   "params: the mockup's vintage sampler (it pins tg.eracrush/1) stays unavailable, with the window's reason");
            save (bound, out, "window-params-vintage");
            bound.openParameters ("");
            check (! body.isVisible() && std::abs (bound.effectBounds (1).getY() - bound.effectBounds (0).getY() - fxStep) < 0.01f && std::abs (fxStep - 47) < 0.01f,
                   "params: closed, the effects are 47 px apart again");
            bound.showRefusal ({});
        }
    }

    // the same content again for the size variants: the minimum size (1360 x 860) and with modules collapsed
    {
        W small;
        small.setSize (W::minimumWidth, W::minimumHeight);
        small.setHostConnected (true);
        small.setContent (wc);
        small.transportView().setPosition (wc.position, wc.positionDetail);
        small.transportView().setPlaying (true);   // as the mockup draws it
        small.transportView().setLooping (true);
        check (small.waveform().getWidth() == W::minimumWidth - 298 - 404 - 4 - 24 && small.waveform().getHeight() == W::minimumHeight - 100 - W::minimumDock - 2 - 146 - 222,
               "window: at the minimum size the centre column and the waveform take the change in size");
        check (overlaps (small).empty(), "window: at the minimum size no two components overlap and none leaves the window");
        juce::Image img = small.createComponentSnapshot (small.getLocalBounds(), true, 1.0f);
        juce::FileOutputStream o (out.getChildFile ("window-minimum@1x.png"));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (img, o); }
        W folded;
        folded.setSize (1680, 1050);
        folded.setHostConnected (true);
        folded.setContent (wc);
        folded.setCollapsed ("Pitch", true);
        folded.setCollapsed ("Effects", true);
        folded.setCollapsed ("Recipe versions", true);
        juce::Image img2 = folded.createComponentSnapshot (folded.getLocalBounds(), true, 1.0f);
        juce::FileOutputStream o2 (out.getChildFile ("window-collapsed@1x.png"));
        if (o2.openedOk()) { o2.setPosition (0); o2.truncate(); juce::PNGImageFormat().writeImageToStream (img2, o2); }
    }

    longSource (60.0, false);   // review 03: a minute of stereo, drawn from its levels

    Theme::releaseFonts();   // before JUCE shuts down (ScopedJuceInitialiser_GUI): not with the statics
    std::printf ("%d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
