#pragma once
// Audition of processed samples. A worker renders the session's recipe (sv_render, offline, float64),
// converts the result to an immutable clip at the device rate, and the message thread hands it to the
// real-time engine (sv_engine), which only reads it: no lock, allocation or file access on the audio
// thread. What is heard is the offline render itself (identical to an export of the same render key,
// before word-length conversion), not a real-time approximation.
#include "sv/engine/Audition.h"
#include "sv/render/Render.h"
#include <cstdint>
#include <memory>
#include <string>

namespace sv::editor {

/** Interleaved float32 clip at deviceRate (r8brain conversion when the rates differ). Call off the
    message thread for long renders. clipId identifies the clip in the engine (e.g. a virtual sample id). */
/** `timeline`: which place of which source each frame of `audio` holds (ADR-0042); the clip gets it for its own rate. */
/** `sound`: the render's name for the question before a very loud sound (sv/editor/LoudGuard.h); the peak is measured here, on this very render. */
engine::ClipPtr makeAuditionClip (const render::RenderedAudio& audio, double deviceRate, std::int64_t clipId, engine::Timeline timeline = {}, std::string sound = {}, bool original = false);
/** What `level` of a clip made from this render holds. */
std::shared_ptr<const engine::ClipLevel> clipLevel (const render::RenderedAudio& audio, std::string sound, bool original = false);

} // namespace sv::editor
