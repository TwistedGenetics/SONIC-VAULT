// ADR-0038: every path of the audition engine that existed before exchange(), driven by a fixed script. The output is written as raw floats, so that
// two builds of the engine can be compared bit for bit (compare_engines.sh). exchange() is not used here.
#include "sv/engine/Audition.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace sv::engine;
static std::shared_ptr<AudioClip> clip (std::int64_t id, int channels, int frames, double hz)
{
    auto c = std::make_shared<AudioClip>(); c->sampleId = id; c->sampleRate = 44100; c->channels = channels; c->samples.resize ((std::size_t) (frames * channels));
    for (int i = 0; i < frames; ++i) for (int ch = 0; ch < channels; ++ch) c->samples[(std::size_t) (i * channels + ch)] = (float) (0.4 * std::sin (6.283185307179586 * hz * (1 + 0.01 * ch) * i / 44100 + ch));
    return c;
}
int main (int argc, char** argv)
{
    if (argc != 2 && argc != 3) return 2;
    const int only = argc == 3 ? std::atoi (argv[2]) : 0;    // 2 or 1: outputs with that many channels alone (ADR-0039 changes one channel only)
    std::FILE* f = std::fopen (argv[1], "wb"); if (f == nullptr) return 2;
    std::mt19937 g (38);                               // its sequence is fixed by the standard
    std::vector<std::shared_ptr<AudioClip>> clips;
    for (int i = 0; i < 12; ++i) clips.push_back (clip (i + 1, 1 + i % 2, 400 + 3700 * i, 90 + 70 * i));
    int plays = 0, stops = 0, notes = 0, loops = 0, progressive = 0, places = 0;
    for (const int block : { 512, 128, 37 }) for (const int outputs : { 2, 1 })
    {
        if (only != 0 && outputs != only) continue;
        AuditionEngine e; e.prepare (44100, block);
        std::vector<float> l ((std::size_t) block), r ((std::size_t) block); float* out[2] { l.data(), r.data() };
        std::shared_ptr<AudioClip> loading;
        for (int k = 0; k < 6000; ++k)
        {
            const auto x = g() % 1000, y = g(); const auto& c = clips[y % clips.size()];
            if (x < 25) { e.play (c, y % 5 == 0); ++plays; }                                                        // the browser, Play in order
            else if (x < 45) { e.play (c, y % 3 == 0, (std::int64_t) (y / 16) % c->frames()); ++places; }           // from a place: the editor, A/B, previews
            else if (x < 52) { e.stop(); ++stops; }
            else if (x < 60) { e.setLoop (y % 2 == 0); ++loops; }
            else if (x < 68) e.setVolume ((float) (y % 100) / 100);
            else if (x < 110) { e.noteOn ((int) (y % 24), c, AuditionEngine::velocityGain ((int) (y / 32 % 128)), y % 7 == 0); ++notes; }
            else if (x < 140) e.noteOff ((int) (y % 24));
            else if (x < 143) e.allNotesOff();
            else if (x < 150) { loading = clip (99, 2, 20000, 333); loading->readyFrames = 2000; e.play (loading, false); ++progressive; }
            if (loading && loading->readyFrames >= 0 && k % 3 == 0) { const auto n = loading->readyFrames.load() + 600; loading->readyFrames = n >= 20000 ? -1 : n; }
            e.process (out, outputs, block);
            std::fwrite (l.data(), 4, l.size(), f); if (outputs == 2) std::fwrite (r.data(), 4, r.size(), f);
            const std::int64_t state[4] { e.playingSampleId(), e.positionFrames(), e.lengthFrames(), e.notesSounding() }; std::fwrite (state, 8, 4, f);
            e.collectGarbage();
        }
    }
    std::printf ("%d plays, %d from a place, %d stops, %d repeat changes, %d notes, %d still loading; %ld bytes\n", plays, places, stops, loops, notes, progressive, std::ftell (f));
    std::fclose (f); return 0;
}
