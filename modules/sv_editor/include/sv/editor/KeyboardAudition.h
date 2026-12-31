#pragma once
// P-11: the editor's keyboard (the on-screen keys, the computer keyboard and MIDI) plays the sample. This
// is the headless part: which sound a key plays, and the clip for it.
// - Keys play Sample: a note inside the zone plays the processed render (A · Processed; B · Original or a
//   recipe that does not render: the original) at rate 2^((note - root) / 12), as a sampler does. The clip
//   is made on a worker by resampling that render with r8brain (the engine's own conversion) as if it had
//   been recorded at fs x ratio, so a key plays an offline render, not a real-time approximation.
// - Keys play Slices: key root + i plays slice i (its own render, at its own pitch).
// The audio thread only reads the clips (AuditionEngine, rule 3). A played note never changes the recipe;
// "capture pitch" (EditSession::captureTargetNote) is the only way a note reaches it.
#include "sv/engine/Audition.h"
#include "sv/render/Render.h"
#include <cstdint>
#include <string>
#include <utility>

namespace sv::editor {

struct KeyPlan
{
    enum class Kind { none, sample, slice } kind = Kind::none;
    double ratio = 1;      // sample: the playback rate, 2^(semitones / 12)
    int semitones = 0;     // sample: note - root
    int slice = -1;        // slice: the index of the slice
};

/** What a key plays. Sample: notes inside zone [first, second] (inclusive). Slices: root + i for
    0 <= i < sliceCount. Anything else plays nothing. */
KeyPlan planKey (int note, int root, std::pair<int, int> zone, bool slicesMode, int sliceCount);

/** The zone around a root note: an octave each way (the approved design draws C2–C4 for root C3),
    within MIDI 0 to 127. */
std::pair<int, int> defaultZone (int root);

/** The clip for a note: `audio` resampled from its rate x ratio to deviceRate (worker thread). Its level is that of `audio`, called `sound` (Audition.h). */
engine::ClipPtr noteClip (const render::RenderedAudio& audio, double ratio, double deviceRate, std::int64_t clipId, std::string sound = {}, bool original = false);

/** The computer keyboard's notes (the common DAW layout): A W S E D F T G Y H U J K O L P ; play the
    semitones 0 to 16 above `base`. Returns the note (0..127), or -1 for any other key. */
int qwertyNote (int keyCode, int base);
/** Z lowers and X raises the computer keyboard's octave: -1, +1, or 0 for any other key. */
int qwertyOctaveStep (int keyCode);

} // namespace sv::editor
