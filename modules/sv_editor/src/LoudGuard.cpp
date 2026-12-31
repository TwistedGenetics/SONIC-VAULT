#include "sv/editor/LoudGuard.h"
#include "sv/render/PeakReport.h"
#include <cmath>
#include <utility>

namespace sv::editor {

LoudGuard::Verdict LoudGuard::look (const engine::ClipPtr& c) const
{
    if (c == nullptr || c->level == nullptr || c->level->notFinite || ! std::isfinite (c->level->peak) || c->level->peak < 0) return Verdict::refused;
    if (! (render::levelDb (c->level->peak) > askOverDb)) return Verdict::start;
    return ! c->level->sound.empty() && accepted.count (c->level->sound) != 0 ? Verdict::start : Verdict::ask;
}

std::optional<LoudGuard::Pass> LoudGuard::pass (engine::ClipPtr c) const
{
    if (look (c) != Verdict::start) return std::nullopt;
    return Pass (std::move (c));
}

void LoudGuard::accept (const engine::ClipPtr& c)
{
    if (look (c) == Verdict::ask && ! c->level->sound.empty()) accepted.insert (c->level->sound);
}

std::string LoudGuard::whyRefused (const engine::ClipPtr& c)
{
    if (c == nullptr) return "there is no sound";
    if (c->level == nullptr) return "its peak was not measured";
    return "it holds values that are not numbers";
}

SoundGate::Outcome SoundGate::offer (Way way, engine::ClipPtr clip, Start start, bool dragging)
{
    const auto verdict = rule.look (clip);
    if (verdict == LoudGuard::Verdict::refused)
    {
        if (way == Way::transport) withdraw();
        if (onRefused) onRefused (LoudGuard::whyRefused (clip));
        return Outcome::refused;
    }
    if (verdict == LoudGuard::Verdict::start)
    {
        if (way == Way::transport) withdraw();        // the newest wish of the transport replaces the held one
        start (*rule.pass (std::move (clip)));
        return Outcome::started;
    }
    const bool same = held && ! held->clip->level->sound.empty() && held->clip->level->sound == clip->level->sound;
    const bool shown = held && held->asked;
    held = Held { std::move (clip), std::move (start), way, same && shown };      // the same render again (a key held down, a chord): one question, not one for each
    if (! held->asked && ! dragging) ask();
    else if (shown && ! held->asked && onWithdrawn) onWithdrawn();                // the open question was about an earlier render
    return Outcome::held;
}

void SoundGate::ask()
{
    if (! held || held->asked) return;
    held->asked = true;
    if (onAsk) onAsk (*held->clip->level);
}

void SoundGate::release() { ask(); }

void SoundGate::withdraw()
{
    if (! held) return;
    const bool shown = held->asked;
    held.reset();
    if (shown && onWithdrawn) onWithdrawn();
}

void SoundGate::onlyFor (const std::set<std::string>& sounds)
{
    if (held && sounds.count (held->clip->level->sound) == 0) withdraw();
}

bool SoundGate::playAnyway()
{
    if (! held || ! held->asked) return false;
    auto h = std::move (*held);
    withdraw();
    rule.accept (h.clip);
    if (auto p = rule.pass (h.clip)) h.start (std::move (*p));
    else return false;
    return true;
}

} // namespace sv::editor
