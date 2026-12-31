#pragma once
// The question before a very loud sound (D-74; Review 13 ruling 7, owner's decision D-75, 5). Nothing here limits a sound or turns one down.
//   - "Very loud": the SAMPLE peak of the finished render is more than 6 dB over full scale. Exactly 6 dB is not.
//   - The peak is measured on the render a clip is made from, on the worker that makes it, and travels inside the clip (engine::ClipLevel). So a peak
//     can never belong to another render than the one about to start, whatever order renders finish in.
//   - The app's engine takes a clip only with a LoudGuard::Pass, and only a guard makes one. A new way of starting a sound that forgets the question does
//     not compile. Until the question is answered there is no Pass: the new sound does not start. What sounds already may go on; the original is never a stand-in.
//   - A clip without a measured peak, or with a value that is not a number, does not start.
// Message thread only. The audio thread knows nothing of it.
#include "sv/engine/Audition.h"
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace sv::editor {

/** A sound is asked about above this, in dB over full scale. */
inline constexpr double askOverDb = 6;

class LoudGuard
{
public:
    /** The right to start one clip. Only a guard makes one. */
    class Pass
    {
    public:
        const engine::ClipPtr& clip() const { return sound; }
    private:
        friend class LoudGuard;
        explicit Pass (engine::ClipPtr c) : sound (std::move (c)) {}
        engine::ClipPtr sound;
    };
    enum class Verdict { start, ask, refused };

    Verdict look (const engine::ClipPtr&) const;
    /** Nothing unless look() says start. */
    std::optional<Pass> pass (engine::ClipPtr) const;
    /** An original file played from the lists: it starts while it is still being read, so its peak is not known. It is the person's own file as it is, never an
        edit, and is not asked about (as before D-74). For nothing else. */
    static Pass originalFile (engine::ClipPtr c) { return Pass (std::move (c)); }

    /** "Play Anyway": from now on this sound (its id names the render completely) starts without a question, here. Another render is asked about again. */
    void accept (const engine::ClipPtr&);
    /** Why a refused clip does not start, for a person. */
    static std::string whyRefused (const engine::ClipPtr&);

private:
    std::set<std::string> accepted;
};

/** One place that starts sounds (an editor, the lists, an export sheet), with at most one question open. */
class SoundGate
{
public:
    enum class Way { transport, note };       // note: a key or MIDI. A quiet note does not take back a question about something else
    enum class Outcome { started, held, refused };
    using Start = std::function<void (LoudGuard::Pass)>;

    /** The question is to be shown (again: about another sound), or taken away. */
    std::function<void (const engine::ClipLevel&)> onAsk;
    std::function<void()> onWithdrawn;
    std::function<void (const std::string&)> onRefused;

    /** Starts the clip now, or holds it. While a control is dragged the question waits for release(). The newest held sound is the one asked about. */
    Outcome offer (Way, engine::ClipPtr, Start, bool dragging = false);
    /** The control was let go: the question about what is held comes now. */
    void release();
    /** What is held is no longer wanted: Stop, another edit, the window closes. */
    void withdraw();
    /** The edit has changed and its sounds are now other ones: what is held was an earlier state. */
    void onlyFor (const std::set<std::string>& sounds);

    /** Play Anyway. False: nothing is held. */
    bool playAnyway();
    /** Cancel, and Turn Down to Fit (which then renders anew): the held sound never starts. */
    void cancel() { withdraw(); }

    bool holding() const { return held.has_value(); }
    bool asking() const { return held.has_value() && held->asked; }
    const engine::ClipLevel* heldLevel() const { return held ? held->clip->level.get() : nullptr; }
    const LoudGuard& guard() const { return rule; }

private:
    struct Held { engine::ClipPtr clip; Start start; Way way; bool asked = false; };
    LoudGuard rule;
    std::optional<Held> held;
    void ask();
};

} // namespace sv::editor
