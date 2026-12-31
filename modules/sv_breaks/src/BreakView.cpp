#include "sv/breaks/BreakView.h"
#include "sv/breaks/BreakOut.h"
#include "sv/dsp/Onsets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sv::breaks {

namespace {
std::string seconds (std::int64_t frames, int rate)
{
    char b[48];
    std::snprintf (b, sizeof b, "%.3f s", rate > 0 ? (double) frames / rate : 0.0);
    return b;
}
std::string grouped (std::int64_t n)
{
    auto s = std::to_string (n);
    for (int at = (int) s.size() - 3; at > 0; at -= 3) s.insert ((std::size_t) at, ",");
    return s;
}
std::string plural (std::size_t n, const char* what) { return std::to_string (n) + " " + what + (n == 1 ? "" : "s"); }
Division divisionOf (SliceChoice c) { return c == SliceChoice::sixteenth ? Division::sixteenth : Division::eighth; }
bool onset (const editor::SliceMarker& m) { return m.detector == dsp::onsetMethodVersion; }
constexpr std::size_t maxRemembered = 1000;
} // namespace

BreakView::BreakView (editor::EditSession& s, std::string n, ProjectTempos p, render::RenderOptions o)
    : edit (s), title (std::move (n)), inProjects (std::move (p)), renderOptions (std::move (o))
{
    if (inProjects.only()) chosenProject = 0;                      // one, or several with the same tempo; else a person chooses
    seen = edit.slices();
    seenRegion = region();
}

// ---- what belongs together: markers and the bars they were made with
void BreakView::remember()
{
    if (memory.size() >= maxRemembered) memory.erase (memory.begin());
    memory.push_back ({ region(), edit.slices(), stated });
}

void BreakView::refresh()
{
    if (seen == edit.slices() && seenRegion == region()) return;
    seen = edit.slices();
    seenRegion = region();
    noHits = false;
    refused.clear();
    const auto it = std::find_if (memory.rbegin(), memory.rend(), [&] (const auto& m) { return m.region == seenRegion && m.frames == seen; });
    if (it != memory.rend()) stated = it->bars;
}

// ---- the selected part
std::string BreakView::partText() const { const auto r = region(); return seconds (r.start, r.sampleRate) + " to " + seconds (r.end, r.sampleRate); }

std::string BreakView::formatText() const
{
    const auto r = region();
    const auto ch = edit.recipe().source.channels;
    char khz[32];
    std::snprintf (khz, sizeof khz, "%g kHz", r.sampleRate / 1000.0);
    return grouped (r.length()) + " frames, " + khz + (ch == 1 ? " mono" : ch == 2 ? " stereo" : ", " + std::to_string (ch) + " channels");
}

// ---- 1
bool BreakView::setBars (int n)
{
    if (n < minBars || n > maxBars) return no ("A break has " + std::to_string (minBars) + " to " + std::to_string (maxBars) + " bars.");
    if (const auto t = tempoFromBars (region(), n); ! t) return no (t.error().message);
    if (n == stated) return yes();
    const auto was = choice();
    if (was == SliceChoice::eighth || was == SliceChoice::sixteenth)
    {
        remember();
        const int before = stated;
        stated = n;
        if (! put (divisionOf (was))) { stated = before; return false; }
        return true;
    }
    stated = n;
    return yes();
}

bool BreakView::setBarsText (std::string_view text)
{
    while (! text.empty() && text.front() == ' ') text.remove_prefix (1);
    while (! text.empty() && text.back() == ' ') text.remove_suffix (1);
    if (text.empty() || text.size() > 3 || ! std::all_of (text.begin(), text.end(), [] (char c) { return c >= '0' && c <= '9'; }))
        return no ("The number of bars is a whole number from 1 to 64.");
    return setBars (std::stoi (std::string (text)));
}

Result<Tempo> BreakView::tempo() const
{
    if (stated == 0) return Error { errc::badBars, "Say how many bars this part has." };
    return tempoFromBars (region(), stated);
}
std::string BreakView::tempoText() const { const auto t = tempo(); return t ? bpmText (t->bpm) : "\u2013"; }
std::string BreakView::tempoNote() const { const auto t = tempo(); return t ? "Worked out from the length, in 4/4" : t.error().message; }

// ---- 2
bool BreakView::fits (Division d) const
{
    const auto t = tempo();
    if (! t) return false;
    const auto g = gridSlices (region(), *t, d);
    if (! g) return false;
    std::vector<std::int64_t> lines, open;
    for (std::size_t i = 1; i < g->slices.size(); ++i) lines.push_back (g->slices[i].marker.value);
    bool any = false;
    for (const auto& m : edit.sliceMarkers())
    {
        const bool gridMarker = m.detector == editor::SliceDetection::beatGridId;
        if (! gridMarker && ! m.kept()) return false;
        if (! gridMarker) continue;
        if (! std::binary_search (lines.begin(), lines.end(), m.frame)) return false;
        any = true;
        if (! m.kept()) open.push_back (m.frame);
    }
    return any && open == gridStarts (edit, *g);
}

SliceChoice BreakView::choice() const
{
    if (fits (Division::eighth)) return SliceChoice::eighth;
    if (fits (Division::sixteenth)) return SliceChoice::sixteenth;
    const auto& all = edit.sliceMarkers();
    const bool hits = std::any_of (all.begin(), all.end(), onset) && std::all_of (all.begin(), all.end(), [] (const auto& m) { return onset (m) || m.detector == "user"; });
    return hits ? SliceChoice::hits : SliceChoice::own;
}

bool BreakView::canChoose (SliceChoice c) const { return c == SliceChoice::hits || (c != SliceChoice::own && tempo().ok()); }

bool BreakView::put (Division d)
{
    const auto t = tempo();
    if (! t) return no (t.error().message);
    const auto g = gridSlices (region(), *t, d);                 // on the grid, never moved to a zero crossing (approved drawing)
    if (! g) return no (g.error().message);
    const auto r = applyGridSlices (edit, *g);
    if (! r.ok()) return no (r.errors.front().message);
    remember();
    seen = edit.slices();
    noHits = false;
    return yes();
}

bool BreakView::choose (SliceChoice c)
{
    if (c == SliceChoice::own) return no ("Choose Hits, 1/8 or 1/16.");
    if (c == choice()) return yes();
    remember();
    if (c != SliceChoice::hits) return put (divisionOf (c));
    // Found as in the Edit view (tg.onset.flux/1), without a hit that lies so near the part's end that its slice would be a click: it is the next bar's
    editor::EditResult found;
    const editor::SliceDetection how;
    const auto planned = edit.plannedSlices (how, found);
    if (! found.ok()) return no (found.errors.front().message);
    std::vector<std::int64_t> hits;
    const auto apart = (std::int64_t) std::llround (how.onsets.minGapMs / 1000.0 * region().sampleRate);
    for (const auto& p : planned) if (! p.kept() && region().end - p.frame >= apart) hits.push_back (p.frame);
    const auto r = edit.replaceSlices (std::move (hits), "Detect Slices", dsp::onsetMethodVersion);
    if (! r.ok()) return no (r.errors.front().message);
    remember();
    seen = edit.slices();
    noHits = edit.slices().empty();
    return yes();
}

std::vector<std::int64_t> BreakView::starts() const
{
    std::vector<std::int64_t> v { region().start };
    v.insert (v.end(), edit.slices().begin(), edit.slices().end());
    return v;
}

std::string BreakView::sliceNote() const
{
    const auto now = choice();
    const auto& all = edit.sliceMarkers();
    const auto mine = (std::size_t) std::count_if (all.begin(), all.end(), [] (const auto& m) { return m.detector == "user"; });
    if (now == SliceChoice::own)
    {
        if (noHits) return "No hits were found in this part.";
        if (all.empty()) return tempo() ? "Not sliced yet. Choose Hits, 1/8 or 1/16." : "Not sliced yet. 1/8 and 1/16 need the number of bars.";
        return mine == all.size() ? "At the markers you placed." : "These slices are not on this grid. Choose again to change them.";
    }
    std::string s = now == SliceChoice::hits ? "On the hits. They keep the break\u2019s own timing."
                                             : "On the grid, not on zero crossings. \u201CHits\u201D keeps the break\u2019s own timing.";
    if (mine > 0) s += " " + plural (mine, "marker") + (mine == 1 ? " is yours." : " are yours.");
    return s;
}

std::string BreakView::timingText() const
{
    switch (choice())
    {
        case SliceChoice::eighth: return "Straight MIDI notes on 1/8, without the break\u2019s own swing.";
        case SliceChoice::sixteenth: return "Straight MIDI notes on 1/16, without the break\u2019s own swing.";
        case SliceChoice::hits: return "The MIDI notes follow the hits, with the break\u2019s own timing.";
        case SliceChoice::own: break;
    }
    return "The MIDI notes follow the slice markers.";
}

std::string BreakView::soundNote() const
{
    const auto& r = edit.recipe();
    const bool in = r.envelope.fadeIn.frames > 0, out = r.envelope.fadeOut.frames > 0;
    // these stages remember what came before; a slice has nothing before it
    const auto remembers = [] (const recipe::Effect& e) { const auto* w = std::get_if<recipe::StereoWidthParams> (&e.params); return ! e.bypass && (w == nullptr || w->bassMonoHz.has_value()); };
    const bool effects = std::any_of (r.effects.begin(), r.effects.end(), remembers);
    std::string s = effects ? (in || out ? "Fades and effects start anew in every slice." : "Effects start anew in every slice.")
                    : in && out ? "Every slice has the fades." : in ? "Every slice has the fade-in." : out ? "Every slice has the fade-out." : "";
    if (r.loop.enabled) s += s.empty() ? "The loop is not written." : " The loop is not written.";      // nor its crossfade
    return s;
}

Result<std::vector<GridLine>> BreakView::grid (Division d) const
{
    const auto t = tempo();
    if (! t) return t.error();
    return gridLines (region(), *t, d);
}

std::vector<GridLine> BreakView::lines() const
{
    auto g = grid (choice() == SliceChoice::sixteenth ? Division::sixteenth : Division::eighth);
    return g ? std::move (*g) : std::vector<GridLine> {};
}

// ---- 3
void BreakView::setTargetChoice (TargetChoice c) { source = c; refused.clear(); }

bool BreakView::typeTarget (std::string_view text)
{
    typed = std::string (text);
    if (typed.find_first_not_of (' ') == std::string::npos) { typed.clear(); return yes(); }
    if (const auto t = typedTempo (typed); ! t) return no (t.error().message);
    return yes();
}

void BreakView::chooseProject (int i) { if (i >= 0 && i < (int) inProjects.tempos.size()) { chosenProject = i; refused.clear(); } }

std::optional<Tempo> BreakView::target() const
{
    if (source == TargetChoice::project) return chosenProject < 0 ? std::nullopt : std::optional<Tempo> (inProjects.tempos[(std::size_t) chosenProject]);
    const auto t = typedTempo (typed);
    return t ? std::optional<Tempo> (*t) : std::nullopt;
}

std::string BreakView::targetText() const
{
    const auto to = target();
    if (! to)
    {
        if (source == TargetChoice::typed) return typed.empty() ? "Type a tempo." : typedTempo (typed).error().message;
        if (! inProjects.tempos.empty()) return "Choose a song project.";
        return inProjects.withoutTempo.empty() ? "This sample is in no song project." : "\u201C" + inProjects.withoutTempo.front().name + "\u201D has no tempo.";
    }
    if (source == TargetChoice::project) return bpmText (to->bpm) + " BPM";
    const auto from = tempo();
    if (! from) return from.error().message;
    const auto plan = planTarget (region(), *from, *to, { SourceFrame { region().start } });
    if (! plan) return plan.error().message;
    return seconds (plan->sourceLength, region().sampleRate) + " \u2192 " + seconds (plan->targetLength, region().sampleRate);
}

std::string BreakView::targetNote() const
{
    const auto to = target();
    if (! to) return {};
    if (source == TargetChoice::project) return "from this song project";
    const auto from = tempo();
    if (! from || ! planTarget (region(), *from, *to, { SourceFrame { region().start } })) return {};
    if (from->bpm == to->bpm) return "the same tempo";
    const double change = std::abs (to->bpm.toDouble() / from->bpm.toDouble() - 1.0);
    return std::string (change <= 0.05 ? "a little " : change > 0.25 ? "much " : "") + (less (from->bpm, to->bpm) ? "faster" : "slower");
}

std::vector<BreakView::Way> BreakView::ways() const
{
    Way slices { "Slices to tempo", false, "Not available yet", {} }, akai { "Classic Akai style", false, "Needs both tempos", "Say how many bars this part has, and the target tempo." };
    const auto from = tempo();
    const auto to = target();
    if (from && to)
    {
        const auto all = timeWays (edit.recipe(), *from, *to, renderOptions);
        akai = { akai.name, false, "Not available", {} };
        for (const auto& w : all)
        {
            if (w.id == "slices") slices.reason = w.reason;
            if (w.id.rfind ("akai", 0) != 0 || akai.available) continue;
            akai.available = w.available;
            akai.badge = w.available ? "Available" : "Not available";
            akai.reason = w.reason;
        }
    }
    return { slices, akai };
}

// ---- top and foot
std::string BreakView::undoText() const { return canUndo() ? "Undo " + edit.undoLabel() : "Nothing to undo"; }
bool BreakView::undo()
{
    if (! edit.undo()) return no ("Nothing to undo.");
    refresh();
    return yes();
}

std::string BreakView::breakOutText() const { return "Break Out " + plural (sliceCount(), "slice") + "\u2026"; }

std::string BreakView::whyNoBreakOut() const
{
    if (const auto t = tempo(); ! t) return t.error().message;
    if (edit.slices().empty()) return "Choose Hits, 1/8 or 1/16 first.";
    const auto& r = edit.recipe();
    const std::string own = " Break Out writes the break at its own tempo.";
    if (r.region.reverse) return "The break is reversed. Switch Reverse off first." + own;
    if (r.time.mode != recipe::TimeMode::none) return "The break has a time stretch. Switch it off first." + own;
    if (render::outputFrames (r) != r.region.endFrame - r.region.startFrame) return "The break is repitched. Set its pitch to 0 first." + own;
    if (r.level.normalise.mode != recipe::NormaliseMode::none) return "The break is normalised. Each slice would be made as loud as the others. Switch Normalise off first.";
    if (const auto why = render::checkRenderable (r, renderOptions); ! why.empty()) return "This version cannot write this edit: " + why.front().message;
    if (sliceCount() > (std::size_t) (128 - defaultBaseNote))
        return plural (sliceCount(), "slice") + " do not fit: from note 36 (C1) up there are " + std::to_string (128 - defaultBaseNote) + " notes. Use fewer slices or a shorter part.";
    return {};
}

// ---- keyboard
const std::vector<BreakView::Part>& BreakView::order()
{
    static const std::vector<Part> all { Part::views, Part::undo, Part::close, Part::barsLess, Part::bars, Part::barsMore, Part::slices, Part::target, Part::tempo, Part::play, Part::breakOut };
    return all;
}

BreakView::Part BreakView::next (Part p, bool back)
{
    const auto& all = order();
    const auto at = (std::size_t) (std::find (all.begin(), all.end(), p) - all.begin());
    return all[(at + (back ? all.size() - 1 : 1)) % all.size()];
}

const char* BreakView::nameOf (Part p)
{
    switch (p)
    {
        case Part::views: return "Edit or Break";
        case Part::undo: return "Undo";
        case Part::close: return "Close";
        case Part::barsLess: return "One bar less";
        case Part::bars: return "Number of bars";
        case Part::barsMore: return "One bar more";
        case Part::slices: return "Slices: Hits, 1/8 or 1/16";
        case Part::target: return "Target tempo: Typed or Project";
        case Part::tempo: return "Target tempo";
        case Part::play: return "Play original";
        case Part::breakOut: return "Break Out";
    }
    return "";
}

BreakView::Action BreakView::key (Part p, Key k)
{
    const int by = k == Key::left || k == Key::down ? -1 : k == Key::press ? 0 : 1;
    const auto did = [] (bool ok) { return ok ? Action::done : Action::none; };
    switch (p)
    {
        case Part::views: return k == Key::left ? Action::showEdit : Action::none;          // Break is the one shown
        case Part::undo: return by == 0 ? did (undo()) : Action::none;
        case Part::close: return by == 0 ? Action::close : Action::none;
        case Part::barsLess: return by == 0 ? did (stepBars (-1)) : Action::none;
        case Part::barsMore: return by == 0 ? did (stepBars (1)) : Action::none;
        case Part::bars: return k == Key::up || k == Key::down ? did (stepBars (by)) : Action::none;
        case Part::slices:
        {
            if (by == 0) return Action::none;
            static const SliceChoice all[] = { SliceChoice::hits, SliceChoice::eighth, SliceChoice::sixteenth };
            const auto now = choice();
            const int at = now == SliceChoice::own ? (by > 0 ? -1 : 3) : (int) (std::find (all, all + 3, now) - all);
            const int to = at + by;
            return to < 0 || to > 2 ? Action::none : did (choose (all[to]));
        }
        case Part::target:
        {
            const auto to = by > 0 ? TargetChoice::project : TargetChoice::typed;
            if (by == 0 || to == source) return Action::none;
            setTargetChoice (to);
            return Action::done;
        }
        case Part::tempo:
        {
            if (source != TargetChoice::project || by == 0 || inProjects.tempos.empty()) return Action::none;
            const int to = std::clamp (chosenProject + (k == Key::up || k == Key::left ? -1 : 1), 0, (int) inProjects.tempos.size() - 1);      // a list: down is the next
            if (to == chosenProject) return Action::none;
            chooseProject (to);
            return Action::done;
        }
        case Part::play: return by == 0 ? Action::play : Action::none;
        case Part::breakOut:
            if (by != 0) return Action::none;
            if (const auto why = whyNoBreakOut(); ! why.empty()) { no (why); return Action::none; }
            return Action::breakOut;
    }
    return Action::none;
}

} // namespace sv::breaks
