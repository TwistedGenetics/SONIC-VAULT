#include "sv/render/Renderer.h"
#include "sv/recipe/Recipe.h"
#include <cstdio>
using namespace sv;
int main() {
  auto r = recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", "xxh3-128:00112233445566778899aabbccddeeff", 44100, 2, 88200 });
  r.pitch.transposeSemitones = 3; r.region.endFrame = 44100;
  contracts::PcmInfo info; info.pcmHash = r.source.audioHash; info.sampleRate = 44100; info.channels = 2; info.frames = 88200;
  render::FileRenderer f;
  for (int c = 0; c < 3; ++c) {
    if (c >= 1) { r.loop.enabled = true; r.loop.startFrame = 0; r.loop.endFrame = 44100; r.loop.mode = recipe::LoopMode::forward; }
    if (c == 2) r.pitch.rootNote = recipe::Nullable<recipe::RootNote>::of ({ 48, recipe::RootSource::user });
    contracts::RenderSettings s; s.bitDepth = 16; s.ditherMode = "tpdf"; s.writeRecipeMetadata = true;
    auto k = f.keyFor (info, r, s);
    if (! k) { std::printf ("error %s\n", k.error().message.c_str()); continue; }
    std::printf ("%d %s\n", c, contracts::renderKeyDigest (*k).c_str());
  }
}
