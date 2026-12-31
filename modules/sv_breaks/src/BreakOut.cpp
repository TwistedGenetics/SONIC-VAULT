#include "sv/breaks/BreakOut.h"
#include "sv/recipe/Recipe.h"
#include "sv/render/Render.h"
#include <algorithm>

namespace sv::breaks {

namespace {
std::string sliceName (std::size_t i) { return "Slice " + std::to_string (i + 1); }

/** Why this item is not simply the source from `start` to `end`; empty when it is. */
std::string notAsSource (const exp::ItemInfo& info, const recipe::Recipe* r, const SourceRegion& region, std::int64_t start, std::int64_t end)
{
    if (info.sampleRate != (double) region.sampleRate) return "has another sample rate than the break";
    if (info.ref.kind == contracts::ItemRef::Kind::sample)
        return info.frames == end - start ? "" : "is a file of " + std::to_string (info.frames) + " frames, and the slice has " + std::to_string (end - start);
    if (r == nullptr) return "has no recipe";
    if (r->source.sampleRate != region.sampleRate || r->source.frames != region.sourceFrames) return "comes from another source";
    if (r->region.startFrame != start || r->region.endFrame != end) return "is another part of the source than its marker says; make the slices again";
    if (r->region.reverse) return "is reversed";
    if (r->time.mode != recipe::TimeMode::none) return "is stretched to another tempo";
    if (render::outputFrames (*r) != end - start) return "is repitched, so its length has changed";
    return "";
}

/** Where digits count as numbers, as in Finder: "Hit 2" before "Hit 10". Lower case given. */
bool numbersBefore (const std::string& a, const std::string& b)
{
    const auto digit = [] (char c) { return c >= '0' && c <= '9'; };
    const auto number = [&] (const std::string& s, std::size_t& at)
    {
        while (at < s.size() && s[at] == '0') ++at;
        const auto from = at;
        while (at < s.size() && digit (s[at])) ++at;
        return s.substr (from, at - from);
    };
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        if (digit (a[i]) && digit (b[j]))
        {
            const auto x = number (a, i), y = number (b, j);
            if (x != y) return x.size() != y.size() ? x.size() < y.size() : x < y;
        }
        else if (a[i] != b[j]) return (unsigned char) a[i] < (unsigned char) b[j];
        else { ++i; ++j; }
    }
    return i == a.size() && j < b.size();
}

/** Sorted by name (as a file list or a drop sorts them) the files are in slice order, as text and with digits as numbers. */
bool inSliceOrder (const exp::KitPlan& kp)
{
    std::string before;
    for (const auto& use : kp.uses)
    {
        auto name = kp.plan.items[use[0]].relativePath;
        for (auto& c : name) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
        if (! before.empty() && (name <= before || ! numbersBefore (before, name))) return false;
        before = std::move (name);
    }
    return true;
}

std::string issuesText (const exp::KitPlan& kp)
{
    std::string s;
    for (const auto& i : kp.issues) if (i.severity == exp::KitIssue::Severity::error) s += (s.empty() ? "" : "; ") + i.detail;
    for (const auto& i : kp.plan.issues) if (i.severity == exp::PlanIssue::Severity::error) s += (s.empty() ? "" : "; ") + i.detail;
    return s;
}
} // namespace

std::optional<std::int64_t> tickOf (std::int64_t offset, Fraction beat)
{
    const auto perFrame = over (Fraction { ticksPerBeat, 1 }, beat);
    return perFrame ? roundedTimes (offset, *perFrame, Rounding::halfUp) : std::nullopt;
}

std::optional<std::int64_t> frameOfTick (std::int64_t tick, Fraction beat)
{
    const auto perTick = over (beat, Fraction { ticksPerBeat, 1 });
    return perTick ? roundedTimes (tick, *perTick, Rounding::halfUp) : std::nullopt;
}

Result<BreakOutPlan> planBreakOut (const BreakOutSpec& spec, const exp::ItemCatalogue& catalogue, const exp::RecipeLookup& recipes)
{
    if (auto ok = checkRegion (spec.region); ! ok) return ok.error();
    const auto beat = framesPerBeat (spec.tempo, spec.region.sampleRate);
    if (! beat) return Error { errc::badTempo, "The break has no tempo. Say how many bars it has, or type its tempo." };
    const auto count = spec.slices.size();
    if (count == 0) return Error { errc::badBreakOut, "The break has no slices." };
    if (spec.baseNote < 0 || spec.baseNote > 127) return Error { errc::badBreakOut, "The first note must be 0 to 127." };
    if (count > 128) return Error { errc::tooManySlices, std::to_string (count) + " slices do not fit: MIDI has 128 notes. Use fewer slices or a shorter part." };
    if (count > (std::size_t) (128 - spec.baseNote))
        return Error { errc::tooManySlices, std::to_string (count) + " slices do not fit above note " + std::to_string (spec.baseNote) + ". The first note can be "
                                            + std::to_string (128 - count) + " at most." };

    // the tempo as the file can hold it, and what its rounding does at the far end
    const auto perBeat = over (Fraction { 1000000, 1 }, Fraction { spec.region.sampleRate, 1 });
    const auto exact = perBeat ? times (*perBeat, *beat) : std::nullopt;
    const auto whole = exact ? roundedTimes (1, *exact, Rounding::halfUp) : std::nullopt;
    if (! whole || *whole < 1 || *whole > 0xFFFFFF) return Error { errc::badTempo, "The tempo does not fit a MIDI file." };
    {
        // offset in ticks = length in beats x 960 x |1 - exact / whole|; refused above one half
        const std::int64_t wrong = exact->num > *whole * exact->den ? exact->num - *whole * exact->den : *whole * exact->den - exact->num;
        const auto share = fraction (wrong, exact->num);
        const auto ticks = over (Fraction { spec.region.length(), 1 }, *beat);
        const auto off = share && ticks ? times (*times (*ticks, Fraction { ticksPerBeat, 1 }), *share) : std::nullopt;
        if (! off || less (Fraction { 1, 2 }, *off))
            return Error { errc::badTempo, "A MIDI file cannot hold this tempo exactly enough for a part this long. Use a shorter part." };
    }

    BreakOutPlan plan;
    plan.microsecondsPerBeat = *whole;
    plan.kit.name = spec.name;
    plan.kit.format = exp::ProgramFormat::sfz;
    std::string sourceHash;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto& s = spec.slices[i];
        const std::int64_t start = s.start.value, end = i + 1 < count ? spec.slices[i + 1].start.value : spec.region.end;
        if ((i == 0 && start != spec.region.start) || start < spec.region.start || end > spec.region.end || end <= start)
            return Error { errc::badBreakOut, sliceName (i) + " does not follow on from the one before inside the selected part." };
        auto info = catalogue.describe (s.item);
        if (! info) return info.error();
        const recipe::Recipe* r = info->ref.kind == contracts::ItemRef::Kind::virtualSample && recipes ? recipes (*info) : nullptr;
        if (const auto why = notAsSource (*info, r, spec.region, start, end); ! why.empty())
            return Error { errc::sliceNotAsSource, sliceName (i) + " (" + info->name + ") " + why + ". Break Out writes the break at its own tempo." };
        if (r != nullptr)
        {
            if (sourceHash.empty()) sourceHash = r->source.audioHash;
            else if (sourceHash != r->source.audioHash) return Error { errc::sliceNotAsSource, sliceName (i) + " (" + info->name + ") comes from another source." };
        }
        const auto on = tickOf (start - spec.region.start, *beat);
        if (! on) return Error { errc::badBreakOut, "The break is too long for a MIDI file." };
        if (i > 0 && *on <= plan.notes.back().tick)
            return Error { errc::slicesTooClose, "Slices " + std::to_string (i) + " and " + std::to_string (i + 1)
                                                 + " start less than one MIDI tick apart. Move or remove one of their markers." };
        SliceNote n;
        n.note = spec.baseNote + (int) i;
        n.tick = *on;
        n.start = s.start;
        n.end = SourceFrame { end };
        plan.notes.push_back (n);
        exp::KitPad pad;
        pad.note = n.note;
        pad.layers.push_back ({ s.item, 1, 127, 0 });
        plan.kit.pads.push_back (std::move (pad));
    }
    const auto last = tickOf (spec.region.length(), *beat);
    if (! last) return Error { errc::badBreakOut, "The break is too long for a MIDI file." };
    MidiClip clip { spec.name, *whole, {}, *last };
    for (std::size_t i = 0; i < count; ++i)
    {
        auto& n = plan.notes[i];
        n.offTick = std::max (n.tick + 1, i + 1 < count ? plan.notes[i + 1].tick : *last);
        clip.notes.push_back ({ n.tick, n.offTick, n.note, 127 });
    }
    auto midi = writeMidi (clip);
    if (! midi) return midi.error();
    plan.midi = std::move (*midi);

    auto kit = exp::planKit (plan.kit, catalogue, spec.settings);
    if (kit && ! kit->hasErrors() && ! inSliceOrder (*kit))
    {
        // slice 10 would come before slice 2: the slice's number goes in front of each name
        auto numbered = spec.settings;
        numbered.fileTemplate = (count < 100 ? "{global:02} " : "{global:03} ") + numbered.fileTemplate;
        kit = exp::planKit (plan.kit, catalogue, numbered);
    }
    if (! kit) return kit.error();
    if (kit->hasErrors()) return Error { exp::errc::invalidPlan, issuesText (*kit) };
    plan.kitPlan = std::move (*kit);
    plan.sfzPath = exp::kitProgramPath (plan.kit, plan.kitPlan);
    plan.midiPath = plan.sfzPath.substr (0, plan.sfzPath.rfind ('.')) + "." + midiFileKind;

    plan.mapping.push_back (std::string (breakOutVersion) + ", " + midiWriterVersion + ": tempo " + bpmText (spec.tempo.bpm, 4) + " BPM (" + std::to_string (spec.tempo.bpm.num) + "/"
                            + std::to_string (spec.tempo.bpm.den) + "), origin " + tempoOriginName (spec.tempo.origin)
                            + (spec.tempo.origin == TempoOrigin::source ? ", " + std::to_string (spec.tempo.bars) + " bars" : "")
                            + (spec.tempo.project ? ", project " + spec.tempo.project->uuid : "") + ", 4/4, " + std::to_string (ticksPerBeat)
                            + " ticks a beat, source frames " + std::to_string (spec.region.start) + "-" + std::to_string (spec.region.end) + " at "
                            + std::to_string (spec.region.sampleRate) + " Hz");
    for (std::size_t i = 0; i < count; ++i)
    {
        auto& n = plan.notes[i];
        n.file = plan.kitPlan.plan.items[plan.kitPlan.uses[i][0]].relativePath;
        plan.mapping.push_back ("slice " + std::to_string (i + 1) + ": note " + std::to_string (n.note) + ", tick " + std::to_string (n.tick) + ", source frames "
                                + std::to_string (n.start.value) + "-" + std::to_string (n.end.value) + ", file " + n.file);
    }
    return plan;
}

exp::ExportReport runBreakOut (const BreakOutPlan& plan, exp::ExportRequest request, exp::ExportFs& fs, exp::ItemSource& source)
{
    request.replace.reset();                                    // an existing folder is never written into, confirmed or not
    request.plannedExtraFiles = { plan.sfzPath, plan.midiPath };
    request.extraFiles = [&plan] (const exp::ExportPlan&, const std::vector<exp::ItemOutcome>& written)
    {
        auto files = exp::kitPrograms (plan.kit, plan.kitPlan, written);
        exp::ExtraFile midi;
        midi.relativePath = plan.midiPath;
        midi.content = plan.midi;
        midi.kind = midiFileKind;
        midi.zones = plan.notes.size();
        midi.notes = plan.mapping;
        files.push_back (std::move (midi));
        return files;
    };
    // set, it makes the export whole or not there (ExportRequest)
    auto asked = std::move (request.sourceProblem);
    request.sourceProblem = [&fs, asked] (const exp::PlannedItem& p) -> std::optional<Error>
    {
        if (asked) if (auto why = asked (p)) return why;
        if (! p.info.online || ! fs.exists (p.info.sourcePath)) return Error { exp::errc::sourceMissing, "the source file is missing: " + pathToUtf8 (p.info.sourcePath) };
        return std::nullopt;
    };
    return exp::runExport (plan.kitPlan.plan, request, fs, source);
}

} // namespace sv::breaks
