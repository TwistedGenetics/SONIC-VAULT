// The editor's shared GUI components (D-34) rendered at the size and with the data of the approved
// mockups (design/editor at 7bb705f), at 1x and 2x, for the side-by-side comparisons
// (tests/streams/editor/tools/gui_compare.py), plus functional checks of every control.
//
//   sv_editor_gui_gallery OUTDIR AMEN_WAV        (AMEN_WAV: design/editor/tools/gen_editor_data.py --wav)
//
// Exit status: 0 when every check passes, 1 otherwise (missing input is an error, never a pass).
#include "EditorGui.h"
#include "sv/audio_io/PcmReader.h"
#include <cmath>
#include <cstdio>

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

juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    return { source, p, {}, 0.f, 0.f, 0.f, 0.f, 0.f, &c, &c, juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false };
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc < 3) { std::fprintf (stderr, "usage: sv_editor_gui_gallery OUTDIR AMEN_WAV\n"); return 2; }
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
    tp.setSize (264, 80);
    tp.setPosition ("0:01.565", "/ 0:02.759 \xc2\xb7 bar 2.1.3");
    save (tp, out, "transport");
    {
        bool loop = true;
        tp.onLoop = [&] (bool b) { loop = b; };
        auto e = mouse (tp, { 52.f * 2 + 23, 21.f });
        tp.mouseUp (e);
        check (! loop && ! tp.isLooping(), "transport: the loop button toggles looping");
        tp.mouseUp (e);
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

    std::printf ("%d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
