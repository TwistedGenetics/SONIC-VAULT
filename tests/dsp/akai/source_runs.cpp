// D-73 (SV-ENG-053), linked as the app is: sound files of any kind through the app's own reader, Repitch, Classic Akai, effects, preview, change of
// rate and the pitch-variant score. Prints a hash a stage and writes its samples, for sources.py. Test tool, never shipped.
// source_runs DUMPDIR FILE...      line: file stage hash; for the joins and the score the values themselves
#include "../../../app/AkaiChainCheck.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/editor/EditorDocument.h"
#include "sv/engine/Audition.h"
#include "sv/render/Renderer.h"
#include "sv/similarity/PitchVariant.h"

using namespace sv;
using akaichain::Channels;

int main (int argc, char** v)
{
    if (argc < 3) return 2;
    engine::ClipLoader loader (1);                 // the audition loader first, as in the app
    const std::filesystem::path dump = v[1];
    for (int a = 2; a < argc; ++a)
    {
        const std::filesystem::path file = v[a];
        const std::string name = file.filename().string();
        auto say = [&] (const char* stage, const Channels& c)
        {
            std::printf ("%s %s %s\n", name.c_str(), stage, akaichain::hashOf (c).c_str());
            std::ofstream f (dump / (name + "." + stage), std::ios::binary);
            for (std::size_t i = 0; i < c[0].size(); ++i) for (const auto& x : c) f.write ((const char*) &x[i], 8);
        };
        auto reader = audio::PcmReader::open (file);
        if (! reader) { std::fprintf (stderr, "%s: %s\n", name.c_str(), reader.error().message.c_str()); return 1; }
        auto pcm = render::readAll (**reader);
        if (! pcm) return 1;
        Channels decoded;
        for (const auto& c : pcm->channels) decoded.emplace_back (c.begin(), c.end());
        say ("decoded", decoded);

        auto r = recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", (*reader)->info().pcmHash, pcm->sampleRate, (std::int64_t) pcm->channels.size(), pcm->frames() });
        r.pitch.transposeSemitones = 3; r.pitch.fineCents = 17;
        const auto pitched = render::renderAudio (*pcm, r);
        if (! pitched) return 1;
        say ("repitch", pitched->channels);
        r.time.mode = recipe::TimeMode::ratio; r.time.ratio = 1.3; r.time.algorithm = recipe::TimeAlgorithm::akaiRevised; r.time.akai = recipe::AkaiParams { 1000, std::nullopt };
        const auto stretched = render::renderAudio (*pcm, r);
        if (! stretched) return 1;
        say ("repitch+akai", stretched->channels);
        dsp::AkaiStretcher s (dsp::AkaiMode::revised, 1000);
        dsp::StretchRequest q;
        q.sampleRate = pcm->sampleRate; q.channels = (int) pcm->channels.size(); q.timeRatio = 1.3;
        Channels hand (pcm->channels.size(), std::vector<double> ((std::size_t) stretched->frames()));
        std::vector<const double*> from;
        std::vector<double*> to;
        for (const auto& c : pitched->channels) from.push_back (c.data());
        for (auto& c : hand) to.push_back (c.data());
        if (! s.process (q, from.data(), pitched->frames(), to.data(), stretched->frames(), nullptr)) return 1;
        std::printf ("%s joins ", name.c_str());
        for (std::size_t i = 0; i < s.joins().size(); ++i) std::printf (i > 0 ? ",%lld" : "%lld", (long long) s.joins()[i].source);
        std::printf ("\n");

        r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt, recipe::EqParams { std::nullopt, { { recipe::EqBandKind::peak, 1000.0, -6.0, 2.0 } } } });
        r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.svf/1", std::nullopt, recipe::FilterParams { recipe::FilterShape::lowpass, 6000, 0.3, 12 } });
        r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4c", false, "tg.transient/1", std::nullopt, recipe::TransientParams { 4, -3, 0.5 } });
        r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4d", false, "tg.vintage/1", std::nullopt, recipe::VintageSamplerParams { recipe::SamplerMachine::mpc60, 0.3, 0.7 } });
        r.envelope.fadeOut = { 500, recipe::Curve::linear, std::nullopt };
        const auto all = render::renderAudio (*pcm, r);
        if (! all) { std::fprintf (stderr, "%s\n", all.error().message.c_str()); return 1; }
        say ("all", all->channels);

        const auto clip = editor::EditorDocument::processedClip (std::make_shared<const render::SourcePcm> (*pcm), r, 48000, 1, {});
        if (! clip) return 1;
        say ("preview48k", { std::vector<double> ((*clip)->samples.begin(), (*clip)->samples.end()) });
        render::RenderedAudio plain;
        plain.sampleRate = pcm->sampleRate;
        plain.channels = decoded;
        const auto converted = render::convertAudio (std::move (plain), pcm->sampleRate == 48000 ? 44100 : 48000, (int) decoded.size());
        if (! converted) return 1;
        say ("converted", converted->channels);

        render::SourcePcm copy;
        copy.sampleRate = pcm->sampleRate;
        for (const auto& c : pitched->channels) copy.channels.emplace_back (c.begin(), c.end());
        const auto one = similarity::preparePitchVariantItem (render::MemoryPcmSource (*pcm)), two = similarity::preparePitchVariantItem (render::MemoryPcmSource (copy));
        if (one && two)
        {
            const auto m = similarity::verifyPitchVariant (*one, *two);
            std::printf ("%s score %.17g,%.17g,%s\n", name.c_str(), m.effectiveV02(), m.semitones, m.mode.c_str());
        }
        else std::printf ("%s score none\n", name.c_str());
    }
    return 0;
}
