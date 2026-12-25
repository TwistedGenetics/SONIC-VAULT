// D-57 section 6: renders a fixture through the application's own code, twice: the EXPORT path (FileRenderer, a 32-bit
// float WAV) and the PREVIEW path (EditorDocument::processedClip, the clip the audio engine plays, at the device rate).
// It measures nothing: tests/dsp/dsplab/verify.py measures the files, with DSP-Lab or with its own references.
//   sv_reference_render IN.wav OUTDIR NAME DEVICE_RATE [--width W] [--bypass] [--gain DB] [--reverse]
//                       [--region START END] [--loop START END] [--semitones N] [--root MIDI]
// Writes NAME.export.wav and NAME.preview.f32 (interleaved float32) and prints one line of JSON. A stage the renderer refuses is
// reported with its code and NO file is written: the tool never falls back to the original.
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/editor/EditorDocument.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    namespace fs = std::filesystem;
    using namespace sv;
    if (argc < 5) { std::fprintf (stderr, "usage: see the head of reference_render.cpp\n"); return 2; }
    const fs::path in = argv[1], out = argv[2];
    const std::string name = argv[3];
    const double device = std::atof (argv[4]);
    fs::create_directories (out);
    json::Value j = json::Value::object();
    j.set ("name", name);
    auto finish = [&j] (int rc) { std::printf ("%s\n", json::write (j).c_str()); return rc; };
    auto reader = audio::PcmReader::open (in);
    if (! reader) { j.set ("open_error", reader.error().code); return finish (1); }
    const auto& info = (*reader)->info();
    auto all = render::readAll (**reader);
    if (! all) { j.set ("open_error", all.error().code); return finish (1); }
    auto pcm = std::make_shared<const render::SourcePcm> (*std::move (all));
    auto r = recipe::makeNeutral ({ "00000000-0000-4000-8000-000000000001", info.pcmHash, (std::int64_t) info.sampleRate, info.channels, info.frames });
    bool bypass = false, width = false;
    double w = 1;
    for (int i = 5; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto num = [&] { return i + 1 < argc ? std::atof (argv[++i]) : 0.0; };
        if (a == "--width") { width = true; w = num(); }
        else if (a == "--bypass") bypass = true;
        else if (a == "--gain") r.level.gainDb = num();
        else if (a == "--reverse") r.region.reverse = true;
        else if (a == "--region") { r.region.startFrame = (std::int64_t) num(); r.region.endFrame = (std::int64_t) num(); }
        else if (a == "--loop") { r.loop.enabled = true; r.loop.startFrame = (std::int64_t) num(); r.loop.endFrame = (std::int64_t) num(); r.loop.mode = recipe::LoopMode::forward; }
        else if (a == "--semitones") r.pitch.transposeSemitones = (std::int64_t) num();
        else if (a == "--root") r.pitch.rootNote = recipe::Nullable<recipe::RootNote>::of ({ (std::int64_t) num(), recipe::RootSource::user });
        else { std::fprintf (stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (width)
    {
        recipe::Effect e;
        e.id = "00000000-0000-4000-8000-000000000002";
        e.bypass = bypass;
        e.algorithm = dsp::widthMethod;
        e.params = recipe::StereoWidthParams { w, std::nullopt };
        r.effects.push_back (e);
    }
    render::FileRenderer renderer;
    render::RenderSettings s;
    s.bitDepth = 32;
    s.floatOutput = true;
    s.writeRecipeMetadata = true;   // as every export asks (SV-ENG-001); the fixtures are unchanged
    const auto tmp = out / ("tmp-" + name);
    fs::create_directories (tmp);
    auto made = renderer.render (**reader, r, s, tmp, {});
    if (! made) { j.set ("export_error", made.error().code); j.set ("export_message", made.error().message); }
    else
    {
        fs::rename (made->file, out / (name + ".export.wav"));
        j.set ("export_frames", made->frames);
        j.set ("export_sha256", made->outputSha256);
        if (made->loop) { j.set ("loop_start", made->loop->first); j.set ("loop_end", made->loop->second); }
    }
    fs::remove_all (tmp);
    auto clip = editor::EditorDocument::processedClip (pcm, r, device, 1);
    if (! clip) { j.set ("preview_error", clip.error().code); j.set ("preview_message", clip.error().message); }
    else
    {
        const auto& c = **clip;
        const auto n = c.frames();
        std::ofstream f (out / (name + ".preview.f32"), std::ios::binary);
        f.write (reinterpret_cast<const char*> (c.samples.data()), (std::streamsize) (n * c.channels * (std::int64_t) sizeof (float)));
        j.set ("preview_frames", n);
        j.set ("preview_channels", c.channels);
        j.set ("preview_rate", c.sampleRate);
    }
    return finish (0);
}
