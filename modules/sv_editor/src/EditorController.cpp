#include "sv/editor/EditorController.h"
#include "sv/core/Util.h"
#include "sv/dsp/AkaiStretch.h"
#include "sv/dsp/Eq.h"
#include "sv/dsp/StereoWidth.h"
#include "sv/dsp/Svf.h"
#include "sv/dsp/Transient.h"
#include "sv/dsp/Vintage.h"
#include "sv/recipe/NumberText.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <tuple>

namespace sv::editor {

using namespace sv::recipe;

namespace {

const std::string kMinus = "\xe2\x88\x92";    // U+2212, the window's minus sign
const std::string kDash = "\xe2\x80\x93";     // U+2013 between two positions
const std::string kDot = " \xc2\xb7 ";        // " · "
const std::string kNone = "\xe2\x80\x94";     // U+2014 for "nothing set"

// A history label is "title\tdetail"; the detail is optional.
std::string label (const std::string& title, const std::string& detail = {}) { return detail.empty() ? title : title + "\t" + detail; }
std::pair<std::string, std::string> splitLabel (const std::string& s)
{
    const auto tab = s.find ('\t');
    if (tab == std::string::npos) return { s, {} };
    return { s.substr (0, tab), s.substr (tab + 1) };
}

// "+3", "−5", "0" (integers); fixed decimals with the window's minus sign otherwise.
std::string signedInt (std::int64_t v) { return v > 0 ? "+" + std::to_string (v) : v < 0 ? kMinus + std::to_string (-v) : "0"; }
std::string fixed (double v, int decimals, bool plus = false)
{
    char buf[64];
    std::snprintf (buf, sizeof buf, "%.*f", decimals, std::abs (v));
    const bool zero = std::string (buf).find_first_not_of ("0.") == std::string::npos;
    return (v < 0 && ! zero ? kMinus : (plus && v > 0 && ! zero ? "+" : "")) + std::string (buf);
}

std::string curveName (Curve c)
{
    switch (c)
    {
        case Curve::linear: return "linear";
        case Curve::equalPower: return "eq. power";
        case Curve::exponential: return "exp.";
        case Curve::logarithmic: return "log.";
        case Curve::sCurve: return "S-curve";
    }
    return "linear";
}

std::string ms (std::int64_t frames, std::int64_t rate)
{
    if (rate <= 0) return std::to_string (frames) + " fr";
    return std::to_string ((std::int64_t) std::llround ((double) frames * 1000.0 / (double) rate)) + " ms";
}

std::string hz (double f)
{
    if (f >= 1000) return fixed (f / 1000.0, std::fmod (f, 1000.0) == 0 ? 0 : 1) + " kHz";
    return fixed (f, std::fmod (f, 1.0) == 0 ? 0 : 1) + " Hz";
}

std::string bandText (const EqBand& b)
{
    switch (b.kind)
    {
        case EqBandKind::highpass: return "High-pass " + hz (b.freqHz) + kDot + "12 dB/oct";
        case EqBandKind::lowpass: return "Low-pass " + hz (b.freqHz) + kDot + "12 dB/oct";
        case EqBandKind::lowShelf: return "Low shelf " + hz (b.freqHz) + " " + fixed (b.gainDb, 1, true) + " dB";
        case EqBandKind::highShelf: return "High shelf " + hz (b.freqHz) + " " + fixed (b.gainDb, 1, true) + " dB";
        case EqBandKind::peak: return "Peak " + hz (b.freqHz) + " " + fixed (b.gainDb, 1, true) + " dB";
    }
    return {};
}

std::string machineName (SamplerMachine m)
{
    switch (m)
    {
        case SamplerMachine::sp1200: return "SP-1200 style";
        case SamplerMachine::mpc60: return "MPC60 style";
        case SamplerMachine::s950: return "S950 style";
        case SamplerMachine::s1000: return "S1000 style";
        case SamplerMachine::amiga: return "Amiga style";
    }
    return {};
}

std::string filterShapeName (FilterShape s)
{
    switch (s)
    {
        case FilterShape::lowpass: return "Low-pass";
        case FilterShape::highpass: return "High-pass";
        case FilterShape::bandpass: return "Band-pass";
        case FilterShape::notch: return "Notch";
    }
    return {};
}

// The display name and detail of an effect (the mockup's: a single pass band is a "Filter").
std::pair<std::string, std::string> describe (const Effect& e)
{
    if (const auto* eq = std::get_if<EqParams> (&e.params))
    {
        const bool pass = eq->bands.size() == 1 && (eq->bands[0].kind == EqBandKind::highpass || eq->bands[0].kind == EqBandKind::lowpass);
        std::string d;
        for (const auto& b : eq->bands) d += (d.empty() ? "" : kDot) + bandText (b);
        return { pass ? "Filter" : "Equaliser", d.empty() ? "flat" : d };
    }
    if (const auto* w = std::get_if<StereoWidthParams> (&e.params))
        return { "Stereo width", std::to_string ((std::int64_t) std::llround (w->width * 100)) + " %" + (w->width == 1.0 ? kDot + "no change" : std::string()) };   // SV-BETA-002: as added, it does nothing yet
    if (const auto* c = std::get_if<CompressorParams> (&e.params))
        return { "Compressor", fixed (c->thresholdDb, 0) + " dB" + kDot + fixed (c->ratio, c->ratio == std::floor (c->ratio) ? 0 : 1) + " : 1" + kDot
                                   + fixed (c->attackMs, c->attackMs == std::floor (c->attackMs) ? 0 : 1) + " ms" };
    if (const auto* v = std::get_if<VintageSamplerParams> (&e.params))
        return { "Vintage sampler", machineName (v->machine) + kDot + "drive " + fixed (v->drive, 2)
                                        + (v->mix != 1 ? kDot + "mix " + std::to_string ((std::int64_t) std::llround (v->mix * 100)) + " %" : std::string()) };
    if (const auto* f = std::get_if<FilterParams> (&e.params))
    {
        return { "Filter", filterShapeName (f->shape) + kDot + cutoffText (f->cutoffHz) };        // as approved (D-75); the slope is in its body
    }
    if (std::holds_alternative<SaturationParams> (e.params)) return { "Saturation", std::string (toString (std::get<SaturationParams> (e.params).model)) };
    if (std::holds_alternative<SoftClipParams> (e.params)) return { "Soft clip", fixed (std::get<SoftClipParams> (e.params).ceilingDbfs, 1) + " dBFS" };
    if (const auto* t = std::get_if<TransientParams> (&e.params))
    {
        return { "Transient shaper", "Attack " + fixed (t->attackDb, 1, true) + kDot + "sustain " + fixed (t->sustainDb, 1, true) + " dB" };
    }
    return { std::string (e.type()), {} };
}

/** Review 10, decision 7: an effect that renders and has no controls: no command makes one or switches one on. The filter has them since D-75, the transient shaper
    since D-77 (shaperHasControls). This is the only place that says which effects these are. */
std::string withoutControls (const Effect& e)
{
    if (! std::holds_alternative<TransientParams> (e.params) || shaperHasControls) return {};
    const std::string name = "transient shaper";
    if (e.bypass) return "The " + name + " is switched off in this edit. It has no controls in this version, so it cannot be switched on here. "
                         "If it was on before, Undo or an earlier version brings it back. Its settings are kept.";
    return "The " + name + " has no controls in this version. This edit is played and exported with it, as it was saved. It can be switched off; then only Undo or an earlier version brings it back.";
}

std::string lower (std::string s)
{
    if (! s.empty() && s[0] >= 'A' && s[0] <= 'Z') s[0] = (char) (s[0] - 'A' + 'a');
    return s;
}

std::vector<std::string> messages (const std::vector<Error>& errors)
{
    std::vector<std::string> out;
    for (const auto& e : errors) out.push_back (e.message);
    return out;
}

/** What the renderer says against this effect, switched on, beyond the rest of the recipe. */
std::vector<std::string> refusalsOf (const Effect& e, const Recipe& r, const render::RenderOptions& options)
{
    Recipe probe = r, base = r;
    base.effects.clear();
    probe.effects = { e };
    probe.effects[0].bypass = false;
    const auto without = messages (render::checkRenderable (base, options));
    std::vector<std::string> own;
    for (auto& m : messages (render::checkRenderable (probe, options)))
        if (std::find (without.begin(), without.end(), m) == without.end()) own.push_back (std::move (m));
    return own;
}

/** The refusals as a person reads them (render::inPlainWords), without a full stop: they are put into sentences. */
std::vector<std::string> plainMessages (const std::vector<Error>& errors, const Recipe& r)
{
    std::vector<std::string> out;
    for (const auto& e : errors)
    {
        out.push_back (render::inPlainWords (e, r));
        if (! out.back().empty() && out.back().back() == '.') out.back().pop_back();
    }
    return out;
}

std::string joined (const std::vector<std::string>& v)
{
    std::string s;
    for (const auto& x : v) s += (s.empty() ? "" : "; ") + x;
    return s;
}

// ---- the parameter commands' text (PB)
std::optional<double> number (std::string t)
{
    for (std::string::size_type at; (at = t.find (kMinus)) != std::string::npos;) t.replace (at, kMinus.size(), "-");
    return parseDouble (t);
}

std::vector<std::string> words (const std::string& s)
{
    std::vector<std::string> out;
    std::string w;
    for (char ch : s)
    {
        if (ch == ' ') { if (! w.empty()) out.push_back (w); w.clear(); }
        else w += ch;
    }
    if (! w.empty()) out.push_back (w);
    return out;
}

std::optional<Curve> curveNamed (const std::string& n)
{
    for (auto c : { Curve::linear, Curve::equalPower, Curve::sCurve, Curve::exponential, Curve::logarithmic })
        if (toString (c) == n) return c;
    return std::nullopt;
}

std::optional<SamplerMachine> machineNamed (const std::string& n)
{
    for (auto m : { SamplerMachine::sp1200, SamplerMachine::mpc60, SamplerMachine::s950, SamplerMachine::s1000, SamplerMachine::amiga })
        if (toString (m) == n) return m;
    return std::nullopt;
}

std::optional<EqBandKind> kindNamed (const std::string& n)
{
    for (auto k : { EqBandKind::peak, EqBandKind::lowShelf, EqBandKind::highShelf, EqBandKind::highpass, EqBandKind::lowpass })
        if (toString (k) == n) return k;
    return std::nullopt;
}

/** 0 Classic, 1 Revised, 2 Hard; nullopt for a stretch that is not the Classic Akai style. */
std::optional<int> akaiIndex (const Time& t)
{
    if (t.mode == TimeMode::none || ! t.algorithm) return std::nullopt;
    switch (*t.algorithm)
    {
        case TimeAlgorithm::akaiClassic: return 0;
        case TimeAlgorithm::akaiRevised: return 1;
        case TimeAlgorithm::akaiHard: return 2;
        case TimeAlgorithm::transparent: case TimeAlgorithm::akaizer: break;
    }
    return std::nullopt;
}
std::string plain (double v) { char b[32]; std::snprintf (b, sizeof b, "%.7g", v); return b; }
const char* const akaiNames[] = { "Classic", "Revised", "Hard" };

std::string percent (double w) { return std::to_string ((std::int64_t) std::llround (w * 100)) + " %"; }

} // namespace

std::string cutoffText (double f)
{
    const bool whole = std::abs (f - std::round (f)) < 0.05 || f >= 1000;
    return (whole ? groupedNumber ((std::int64_t) std::llround (f)) : fixed (f, 1)) + " Hz";
}

std::string groupedNumber (std::int64_t v)
{
    const bool neg = v < 0;
    std::string d = std::to_string (neg ? -v : v), out;
    for (std::size_t i = 0; i < d.size(); ++i)
    {
        if (i > 0 && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return (neg ? kMinus : "") + out;
}

EditorController::EditorController (Recipe initial, std::shared_ptr<const render::SourcePcm> pcm, render::RenderOptions o, std::string knownHash)
    : edit (std::move (initial), pcm), source (std::move (pcm)), options (o)
{
    if (! source) throw std::invalid_argument ("EditorController: the source PCM is required");
    info.channels = (int) source->channels.size();
    info.sampleRate = source->sampleRate;
    info.frames = source->frames();
    info.pcmHash = knownHash.empty() ? render::pcmHash (*source) : std::move (knownHash);
}

std::optional<double> EditorController::beatGridTempo() const
{
    const auto& t = edit.recipe().time.sourceBpm;
    if (t && *t > 0) return *t;
    if (sourceTempo && *sourceTempo > 0) return sourceTempo;
    return std::nullopt;
}

Applied EditorController::applyEdit (const std::string& stepLabel, const std::function<EditResult()>& fn)
{
    const std::string before = canonicalJson (edit.recipe());
    const auto slicesBefore = edit.slices();
    edit.beginGesture (stepLabel);
    EditResult r = fn();
    Applied a;
    if (! r.ok())
    {
        // a refused edit inside the gesture may follow one that succeeded (a region's two markers): nothing stays
        edit.cancelGesture();
        a.kind = Applied::Kind::refused;
        for (const auto& d : r.errors) a.errors.push_back ((d.path.empty() ? "" : d.path + ": ") + d.message);
        return a;
    }
    edit.endGesture();
    a.kind = r.changed || canonicalJson (edit.recipe()) != before || edit.slices() != slicesBefore ? Applied::Kind::recipe : Applied::Kind::view;
    a.notes = r.notes;
    return a;
}

std::vector<std::string> EditorController::newRefusals (const Recipe& probe) const
{
    const auto now = messages (render::checkRenderable (edit.recipe(), options));
    std::vector<std::string> out;
    const auto errors = render::checkRenderable (probe, options);
    const auto plain = plainMessages (errors, probe);
    for (std::size_t i = 0; i < errors.size(); ++i)      // compared by the technical text, said in plain words
        if (std::find (now.begin(), now.end(), errors[i].message) == now.end()) out.push_back (plain[i]);
    return out;
}

Fit EditorController::fit (const Headroom& h) const
{
    const auto no = [] (const std::string& why) { return Fit { 0, "Not turned down: " + why + " Nothing was changed." }; };
    const auto& r = edit.recipe();
    using S = Headroom::State;
    if (h.state() == S::nothing || h.state() == S::measuring || h.id() != soundName (r)) return no ("the peak of this edit is still being measured.");
    if (h.state() == S::failed) return no ("the peak is not known (" + h.reason() + ").");
    if (h.state() != S::over) return no ("this edit does not exceed full scale.");
    if (r.level.normalise.mode != NormaliseMode::none)
        return no ("Normalise is on. It comes after Gain and sets the level again. Switch Normalise off first, or lower its target.");
    const double gain = r.level.gainDb + fitPeakDb - render::levelDb (h.report()->peak);
    if (gain < gainDbRange.lo) return no ("this needs Gain at " + fixed (gain, 1, true) + " dB, and the lowest is " + fixed (gainDbRange.lo, 1) + " dB.");
    return { gain, {} };
}

Applied EditorController::turnDownToFit (const Headroom& h)
{
    const auto f = fit (h);
    if (! f.ok()) { Applied x; x.kind = Applied::Kind::refused; x.errors = { f.why }; return x; }
    gestureName.clear();             // a step of its own, never the end of a drag
    gestureDepth.reset();
    gestureRedo.reset();
    auto x = applyEdit (label ("Turn down to fit", "Gain " + fixed (f.gainDb, 1, true) + " dB"), [&] { return edit.setGain (f.gainDb); });
    if (x.kind == Applied::Kind::recipe) savedGain.reset();
    return x;
}

Applied EditorController::parameter (const Command& c)
{
    const auto& r = edit.recipe();
    auto refused = [] (std::vector<std::string> why) { Applied x; x.kind = Applied::Kind::refused; x.errors = std::move (why); return x; };
    auto refusedOne = [&] (std::string why) { return refused ({ std::move (why) }); };
    // the renderer (and, through it, validation) judges the edited recipe before the session takes it
    auto judged = [&] (const Recipe& probe, const std::string& stepLabel, const std::function<EditResult()>& fn)
    {
        if (auto why = newRefusals (probe); ! why.empty()) return refused (std::move (why));
        return applyEdit (stepLabel, fn);
    };

    if (c.name == "fade-in" || c.name == "fade-out")
    {
        const bool in = c.name == "fade-in";
        const Fade& cur = in ? r.envelope.fadeIn : r.envelope.fadeOut;
        Fade f = cur;
        f.frames = c.a;
        if (! c.text.empty())
        {
            const auto w = words (c.text);
            const auto curve = w.empty() ? std::nullopt : curveNamed (w[0]);
            if (! curve) return refusedOne ("\"" + c.text + "\" is not a fade curve (linear, equal_power, s_curve, exponential or logarithmic)");
            f.curve = *curve;
            if (w.size() > 1)
            {
                const auto t = number (w[1]);
                if (! t) return refusedOne ("the tension \"" + w[1] + "\" is not a number");
                f.shape = *t;
            }
        }
        if (f.curve != Curve::exponential && f.curve != Curve::logarithmic) f.shape.reset();   // tension is theirs alone
        if (f.curve == cur.curve && ! cur.shape && f.shape == 0.0) f.shape.reset();   // no tension is tension 0: dragged there and back, nothing changed
        Recipe probe = r;
        (in ? probe.envelope.fadeIn : probe.envelope.fadeOut) = f;
        const std::string which = in ? "Fade in" : "Fade out";
        std::string title, detail = curveName (f.curve);
        if (f.frames != cur.frames) title = which + " " + ms (f.frames, r.source.sampleRate);
        else if (f.curve != cur.curve) title = which + " curve";
        else { title = which + " tension"; detail = fixed (f.shape.value_or (0.0), 2, true); }
        auto x = judged (probe, label (title, detail), [&] { return in ? edit.setFadeIn (f.frames, f.curve, f.shape) : edit.setFadeOut (f.frames, f.curve, f.shape); });
        if (x.kind == Applied::Kind::recipe) savedFades.reset();
        return x;
    }
    if (c.name == "gain")
    {
        const auto db = number (c.text);
        if (! db) return refusedOne ("the gain \"" + c.text + "\" is not a number");
        Recipe probe = r;
        probe.level.gainDb = *db == 0 ? 0.0 : *db;
        auto x = judged (probe, label ("Gain " + fixed (*db, 1, true) + " dB"), [&] { return edit.setGain (*db); });
        if (x.kind == Applied::Kind::recipe) savedGain.reset();
        return x;
    }
    // the effects' parameters: b is the effect
    if (c.b < 0 || (std::size_t) c.b >= r.effects.size()) return refusedOne ("no such effect");
    const auto i = (std::size_t) c.b;
    const auto name = describe (r.effects[i]).first;
    if (c.name == "vintage")
    {
        const auto* v = std::get_if<VintageSamplerParams> (&r.effects[i].params);
        if (v == nullptr) return refusedOne (name + " has no style");
        const auto w = words (c.text);
        if (w.size() != 3) return refusedOne ("a vintage setting is \"<machine> <drive> <mix>\", not \"" + c.text + "\"");
        const auto machine = machineNamed (w[0]);
        if (! machine) return refusedOne ("\"" + w[0] + "\" is not a vintage style (sp1200, mpc60, s950, s1000 or amiga)");
        const auto drive = number (w[1]), mix = number (w[2]);
        if (! drive || ! mix) return refusedOne ("the drive and the mix are numbers, not \"" + c.text + "\"");
        VintageSamplerParams p { *machine, *drive == 0 ? 0.0 : *drive, *mix };
        Recipe probe = r;
        probe.effects[i].params = p;
        std::string title = "Vintage sampler";
        if (p.machine != v->machine) title += " style";
        else if (p.drive != v->drive) title += " drive " + fixed (p.drive, 2);
        else title += " mix " + std::to_string ((std::int64_t) std::llround (p.mix * 100)) + " %";
        return judged (probe, label (title, machineName (p.machine)), [&] { return edit.setEffectParams (i, p); });
    }
    if (c.name == "width")
    {
        const auto* w = std::get_if<StereoWidthParams> (&r.effects[i].params);
        if (w == nullptr) return refusedOne (name + " has no width");
        const auto v = number (c.text);
        if (! v) return refusedOne ("the width \"" + c.text + "\" is not a number");
        StereoWidthParams p = *w;
        p.width = *v;
        Recipe probe = r;
        probe.effects[i].params = p;
        return judged (probe, label ("Stereo width " + percent (*v)), [&] { return edit.setEffectParams (i, p); });
    }
    if (c.name == "filter")      // "<shape> <cutoff_hz> <resonance> <12 or 24>"
    {
        const auto* f = std::get_if<FilterParams> (&r.effects[i].params);
        if (f == nullptr) return refusedOne (name + " has no cut-off");
        const auto w = words (c.text);
        if (w.size() != 4) return refusedOne ("a filter is \"<shape> <cutoff_hz> <resonance> <slope>\", not \"" + c.text + "\"");
        FilterParams p = *f;
        bool known = false;
        for (const auto s : { FilterShape::lowpass, FilterShape::highpass, FilterShape::bandpass, FilterShape::notch }) if (w[0] == toString (s)) { p.shape = s; known = true; }
        if (! known) return refusedOne ("\"" + w[0] + "\" is not a filter shape (lowpass, highpass, bandpass or notch)");
        const auto cut = number (w[1]), res = number (w[2]), slope = number (w[3]);
        if (! cut || ! res || ! slope) return refusedOne ("the cut-off, the resonance and the slope are numbers, not \"" + c.text + "\"");
        if (*slope != 12 && *slope != 24) return refusedOne ("the filter has 12 or 24 dB per octave (2 or 4 poles)");
        const double top = highestCutoff ((double) r.source.sampleRate);
        if (! (*cut >= cutoffRange.lo && *cut <= top)) return refusedOne ("the cut-off goes from 20 Hz to " + cutoffText (top) + " for this sample, not " + cutoffText (*cut));
        if (! resonanceRange.contains (*res)) return refusedOne ("the resonance goes from 0 to 100 %");
        p.cutoffHz = *cut;
        p.resonance = *res == 0 ? 0.0 : *res;
        p.slopeDbOct = (std::int64_t) *slope;
        Recipe probe = r;
        probe.effects[i].params = p;
        const bool poles = p.shape == FilterShape::bandpass || p.shape == FilterShape::notch;        // SPEC-SVF-1, section 2: there 12 and 24 are 2 and 4 poles, not slopes
        const std::string title = p.shape != f->shape ? "Filter " + lower (filterShapeName (p.shape)) : p.cutoffHz != f->cutoffHz ? "Cut-off " + cutoffText (p.cutoffHz)
                                : p.slopeDbOct != f->slopeDbOct ? "Filter " + (poles ? std::to_string (p.slopeDbOct / 6) + "-pole" : std::to_string (p.slopeDbOct) + " dB") : "Resonance " + percent (p.resonance);
        return judged (probe, label (title), [&] { return edit.setEffectParams (i, p); });
    }
    if (c.name == "transient")   // "<attack_db> <sustain_db> <speed>"
    {
        const auto* t = std::get_if<TransientParams> (&r.effects[i].params);
        if (t == nullptr) return refusedOne (name + " has no attack");
        if (const auto why = withoutControls (r.effects[i]); ! why.empty()) return refusedOne (why);
        const auto w = words (c.text);
        const auto a = w.size() == 3 ? number (w[0]) : std::nullopt, s = w.size() == 3 ? number (w[1]) : std::nullopt, v = w.size() == 3 ? number (w[2]) : std::nullopt;
        if (! a || ! s || ! v) return refusedOne ("a transient shaper is \"<attack_db> <sustain_db> <speed>\", not \"" + c.text + "\"");
        if (! shaperDbRange.contains (*a) || ! shaperDbRange.contains (*s)) return refusedOne ("attack and sustain go from " + kMinus + "12 to +12 dB");
        if (! shaperSpeedRange.contains (*v)) return refusedOne ("the speed goes from 0 to 100 %");
        const TransientParams p { *a == 0 ? 0.0 : *a, *s == 0 ? 0.0 : *s, *v == 0 ? 0.0 : *v };
        Recipe probe = r;
        probe.effects[i].params = p;
        const std::string title = p.attackDb != t->attackDb ? "Attack " + fixed (p.attackDb, 1, true) + " dB" : p.sustainDb != t->sustainDb ? "Sustain " + fixed (p.sustainDb, 1, true) + " dB"
                                : "Speed " + percent (*p.speed);
        return judged (probe, label (title), [&] { return edit.setEffectParams (i, p); });
    }
    const auto* eq = std::get_if<EqParams> (&r.effects[i].params);
    if (eq == nullptr) return refusedOne (name + " has no bands");
    EqParams p = *eq;
    if (c.name == "eq-band-remove")
    {
        if (c.a < 0 || (std::size_t) c.a >= p.bands.size()) return refusedOne ("no band " + std::to_string (c.a + 1) + " in the " + lower (name));
        p.bands.erase (p.bands.begin() + (std::ptrdiff_t) c.a);
        Recipe probe = r;
        probe.effects[i].params = p;
        return judged (probe, label ("Remove " + lower (name) + " band " + std::to_string (c.a + 1)), [&] { return edit.setEffectParams (i, p); });
    }
    // eq-band: "<kind> <freq_hz> <gain_db> <q>"
    if (c.a < 0 || (std::size_t) c.a > p.bands.size()) return refusedOne ("no band " + std::to_string (c.a + 1) + " in the " + lower (name));
    const auto w = words (c.text);
    if (w.size() != 4) return refusedOne ("a band is \"<kind> <freq_hz> <gain_db> <q>\", not \"" + c.text + "\"");
    const auto kind = kindNamed (w[0]);
    if (! kind) return refusedOne ("\"" + w[0] + "\" is not a band kind (peak, low_shelf, high_shelf, highpass or lowpass)");
    const auto f = number (w[1]), g = number (w[2]), q = number (w[3]);
    if (! f || ! g || ! q) return refusedOne ("a band's frequency, gain and q are numbers, not \"" + c.text + "\"");
    EqBand b { *kind, *f, *g == 0 ? 0.0 : *g, *q };
    const bool adding = (std::size_t) c.a == p.bands.size();
    if (adding) p.bands.push_back (b);
    else p.bands[(std::size_t) c.a] = b;
    Recipe probe = r;
    probe.effects[i].params = p;
    const std::string title = (adding ? "Add " + lower (name) + " band " : name + " band ") + std::to_string (c.a + 1);
    return judged (probe, label (title, bandText (b)), [&] { return edit.setEffectParams (i, p); });
}

recipe::Time EditorController::akaiTime() const
{
    if (savedTime) return *savedTime;
    const auto& now = edit.recipe().time;
    Time t;
    t.algorithm = TimeAlgorithm::akaiClassic;
    t.akai = AkaiParams { dsp::akaiDefaultCycle, std::nullopt };
    if (now.mode == TimeMode::bpmSync) { t.mode = now.mode; t.sourceBpm = now.sourceBpm; t.targetBpm = now.targetBpm; }   // asked for with another stretch
    else if (now.mode == TimeMode::none && beatGridTempo() && tempoRange.contains (*beatGridTempo()))
    {
        t.mode = TimeMode::bpmSync;
        t.sourceBpm = beatGridTempo();
        t.targetBpm = std::clamp (*t.sourceBpm * render::pitchRatio (edit.recipe()), tempoRange.lo, tempoRange.hi);   // as it is heard: nothing changes yet
    }
    else { t.mode = TimeMode::ratio; t.ratio = now.mode == TimeMode::none ? 1.0 : render::timeRatio (edit.recipe()); }
    return t;
}

Applied EditorController::time (const Command& c)
{
    const auto& r = edit.recipe();
    auto refused = [] (std::vector<std::string> why) { Applied x; x.kind = Applied::Kind::refused; x.errors = std::move (why); return x; };
    const bool turnOff = (c.name == "time-mode" && c.a == 5) || (c.name == "stage" && c.a == 0);
    if (turnOff)
    {
        if (r.time.mode == TimeMode::none && r.time == Time {}) { Applied x; x.kind = Applied::Kind::view; return x; }
        const auto keep = akaiIndex (r.time) ? std::optional<Time> (r.time) : std::nullopt;
        auto a = applyEdit (label ("Time stretch off"), [&] { return edit.clearTime(); });
        if (a.kind == Applied::Kind::recipe && keep) savedTime = keep;
        return a;
    }
    Time t = r.time;
    std::string title = "Time stretch on";
    if (c.name != "time-set")                       // the stage's switch, or a mode of the window's six
    {
        if (c.name == "time-mode" && c.a != 3)
            return refused ({ "this time stretch (stage 5b) is not implemented in renderer " + std::string (render::rendererVersion) + "; the Classic Akai style is" });
        if (akaiIndex (r.time)) { Applied x; x.kind = Applied::Kind::view; return x; }
        t = akaiTime();
    }
    else
    {
        if (! akaiIndex (r.time)) return refused ({ "choose Classic Akai first" });
        const auto w = words (c.text);
        const auto v = w.size() == 2 ? number (w[1]) : std::nullopt;
        if (! v) return refused ({ "a time stretch setting is \"<mode, from, to, ratio or cycle> <number>\", not \"" + c.text + "\"" });
        // out of range, said in the window's words; the renderer's own rules follow below
        if ((w[0] == "from" || w[0] == "to") && ! tempoRange.contains (*v)) return refused ({ "a tempo is 20 to 999 BPM, not " + plain (*v) });
        if (w[0] == "ratio" && ! stretchRange.contains (*v)) return refused ({ "the length can be \xc3\x97" "0.25 to \xc3\x97" "4, not \xc3\x97" + plain (*v) });
        if (w[0] == "cycle" && ! cycleRange.contains (*v)) return refused ({ "a cycle is 20 to 2,000 samples, not " + plain (*v) });
        if (w[0] == "mode" && (*v == 0 || *v == 1 || *v == 2))
        {
            static constexpr TimeAlgorithm algorithms[] = { TimeAlgorithm::akaiClassic, TimeAlgorithm::akaiRevised, TimeAlgorithm::akaiHard };
            t.algorithm = algorithms[(int) *v];
            title = std::string ("Time stretch ") + akaiNames[(int) *v];
        }
        else if (w[0] == "from")                    // what the sound is; by ratio it only names the tempo, by tempo it changes the length
        {
            t.sourceBpm = *v;
            title = "Tempo from " + fixed (*v, 1) + " BPM";
        }
        else if (w[0] == "to")
        {
            const auto from = beatGridTempo();
            if (! from) return refused ({ "type the tempo the sound has now first (the box on the left)" });
            t.mode = TimeMode::bpmSync;
            t.sourceBpm = from;
            t.targetBpm = *v;
            t.ratio.reset();
            t.targetFrames.reset();
            title = "Tempo to " + fixed (*v, 1) + " BPM";
        }
        else if (w[0] == "ratio")
        {
            t.mode = TimeMode::ratio;
            t.ratio = *v;
            t.targetBpm.reset();
            t.targetFrames.reset();
            title = "Time stretch \xc3\x97" + fixed (*v, 3);
        }
        else if (w[0] == "cycle" && *v == std::floor (*v) && std::abs (*v) < 1e9)
        {
            if (! t.akai) t.akai = AkaiParams {};
            t.akai->cycleLength = (std::int64_t) *v;
            title = "Cycle length " + std::to_string ((std::int64_t) *v);
        }
        else return refused ({ "\"" + c.text + "\" is not a time stretch setting" });
    }
    Recipe probe = r;
    probe.time = t;
    const auto now = render::checkRenderable (r, options);
    std::vector<std::string> why;
    for (const auto& e : render::checkRenderable (probe, options))
        if (e.code != "fade_too_long" && e.code != "loop_crossfade_no_room"        // the edit shortens those itself (EditSession::fitToEdit)
            && std::none_of (now.begin(), now.end(), [&] (const Error& o) { return o.message == e.message; })) why.push_back (render::inPlainWords (e, probe));
    if (! why.empty()) return refused (std::move (why));
    auto a = applyEdit (label (title), [&] { return edit.setTime (t); });
    if (a.kind == Applied::Kind::recipe) savedTime.reset();
    return a;
}

Applied EditorController::stage (const std::string& n, bool on)
{
    const auto& r = edit.recipe();
    auto refused = [] (std::string why) { Applied x; x.kind = Applied::Kind::refused; x.errors.push_back (std::move (why)); return x; };
    auto nothing = [] { Applied x; x.kind = Applied::Kind::view; return x; };   // already in that state
    if (n == "1" || n == "3b") return refused ("stage " + n + " is not switched here");
    if (n == "3")
    {
        if (on && ! options.enableProposedMethods) return refused ("DC removal (tg.dc-remove/1) is defined but not yet reviewed; refused unless proposed methods are enabled");
        return refused ("DC removal is not edited from the window yet");
    }
    if (n == "2")
    {
        if (! on)
        {
            if (r.region.startFrame == 0 && r.region.endFrame == r.source.frames) return nothing();
            const auto keep = std::make_pair (r.region.startFrame, r.region.endFrame);
            auto a = applyEdit (label ("Region off", "whole file"), [&] { return edit.resetRegion(); });
            if (a.kind == Applied::Kind::recipe) savedRegion = keep;
            return a;
        }
        if (! savedRegion) return refused ("drag Start or End to set a region");
        const auto [s, e] = *savedRegion;
        auto a = applyEdit (label ("Region on", groupedNumber (s) + " " + kDash + " " + groupedNumber (e)), [&]
        {
            auto x = edit.setEndMarker (e);
            return x.ok() ? edit.setStartMarker (s) : x;
        });
        if (a.kind == Applied::Kind::recipe) savedRegion.reset();
        return a;
    }
    if (n == "4") return applyEdit (on ? "Reverse" : "Reverse off", [&] { return edit.setReverse (on); });
    if (n == "5a")
    {
        if (! on)
        {
            if (pitchBypassed) return nothing();
            const auto keep = std::make_pair (r.pitch.transposeSemitones, r.pitch.fineCents);
            auto a = applyEdit (label ("Bypass pitch"), [&] { return edit.setTranspose (0, 0); });
            if (a.kind != Applied::Kind::refused) { savedPitch = keep; pitchBypassed = true; a.kind = Applied::Kind::recipe; }
            return a;
        }
        if (! pitchBypassed) return nothing();
        const auto keep = savedPitch.value_or (std::make_pair<std::int64_t, double> (0, 0.0));
        auto a = applyEdit (label ("Pitch on", signedInt (keep.first) + " st"), [&] { return edit.setTranspose (keep.first, keep.second); });
        if (a.kind != Applied::Kind::refused) { pitchBypassed = false; savedPitch.reset(); a.kind = Applied::Kind::recipe; }
        return a;
    }
    if (n == "5b") return time ({ "stage", on ? 1 : 0, 0, n, {}, false });
    if (n == "7")
    {
        if (! on)
        {
            if (! r.loop.enabled) return nothing();
            const auto keep = r.loop;
            auto a = applyEdit (label ("Loop off"), [&] { return edit.clearLoop(); });
            if (a.kind == Applied::Kind::recipe) savedLoop = keep;
            return a;
        }
        if (r.loop.enabled) return nothing();
        const Loop keep = savedLoop.value_or (Loop {});
        const auto s = keep.startFrame.value_or (r.region.startFrame), e = keep.endFrame.value_or (r.region.endFrame);
        auto a = applyEdit (label ("Loop on", std::string (toString (keep.mode.value_or (LoopMode::forward)))), [&]
        {
            auto x = edit.setLoop (s, e, keep.mode.value_or (LoopMode::forward));
            if (x.ok() && keep.crossfadeFrames.value_or (0) > 0)
                if (const auto fits = EditSession::fittingCrossfade (edit.recipe(), *keep.crossfadeFrames); fits > 0)
                    x = edit.setLoopCrossfade (fits, keep.crossfadeCurve.value_or (Curve::linear));
            return x;
        });
        if (a.kind == Applied::Kind::recipe) savedLoop.reset();
        return a;
    }
    if (n == "8")
    {
        const auto& env = r.envelope;
        if (! on)
        {
            if (env.fadeIn.frames == 0 && env.fadeOut.frames == 0) return nothing();
            const auto keep = std::make_pair (env.fadeIn, env.fadeOut);
            auto a = applyEdit (label ("Fades off"), [&]
            {
                auto x = edit.setFadeIn (0, env.fadeIn.curve, env.fadeIn.shape);
                return x.ok() ? edit.setFadeOut (0, keep.second.curve, keep.second.shape) : x;
            });
            if (a.kind == Applied::Kind::recipe) savedFades = keep;
            return a;
        }
        if (env.fadeIn.frames > 0 || env.fadeOut.frames > 0) return nothing();   // on already
        if (! savedFades) return refused ("set a fade first: click the Fades row to set its lengths");
        const auto keep = *savedFades;
        auto a = applyEdit (label ("Fades on"), [&]
        {
            const auto longest = render::outputFrames (edit.recipe());   // the sound may have become shorter meanwhile (D-59)
            auto x = edit.setFadeIn (std::min (keep.first.frames, longest), keep.first.curve, keep.first.shape);
            return x.ok() ? edit.setFadeOut (std::min (keep.second.frames, longest), keep.second.curve, keep.second.shape) : x;
        });
        if (a.kind == Applied::Kind::recipe) savedFades.reset();
        return a;
    }
    if (n == "9")
    {
        if (! on)
        {
            if (r.level.gainDb == 0) return nothing();
            const double keep = r.level.gainDb;
            auto a = applyEdit (label ("Gain off"), [&] { return edit.setGain (0); });
            if (a.kind == Applied::Kind::recipe) savedGain = keep;
            return a;
        }
        if (r.level.gainDb != 0) return nothing();   // on already
        if (! savedGain) return refused ("set a gain first: click the Gain row to set it");
        const double keep = *savedGain;
        auto a = applyEdit (label ("Gain " + fixed (keep, 1, true) + " dB"), [&] { return edit.setGain (keep); });
        if (a.kind == Applied::Kind::recipe) savedGain.reset();
        return a;
    }
    if (n == "10")
    {
        if (! on)
        {
            if (r.level.normalise.mode == NormaliseMode::none) return nothing();
            const auto keep = r.level.normalise;
            auto a = applyEdit (label ("Normalise off"), [&] { return edit.setPeakNormalise (std::nullopt); });
            if (a.kind == Applied::Kind::recipe) savedNormalise = keep;
            return a;
        }
        if (r.level.normalise.mode != NormaliseMode::none) return nothing();
        if (savedNormalise)
        {
            const auto keep = *savedNormalise;
            auto a = applyEdit (label ("Normalise on"), [&] { return edit.setNormalise (keep); });
            if (a.kind == Applied::Kind::recipe) savedNormalise.reset();
            return a;
        }
        return applyEdit (label ("Normalise " + fixed (EditSession::defaultPeakNormaliseDb, 1) + " dBFS"), [&] { return edit.normaliseToDefaultPeak(); });
    }
    return refused ("no stage " + n);
}

Applied EditorController::apply (const Command& c)
{
    // a gesture (Command::continues) is one undo step: go back to the state before its first command,
    // then apply this one from there
    std::size_t undone = 0;
    if (c.continues && gestureDepth && gestureName == c.name && edit.undoDepth() >= *gestureDepth)
        while (edit.undoDepth() > *gestureDepth && edit.undo()) ++undone;
    else
    {
        gestureName = c.name;
        gestureDepth = edit.undoDepth();
        gestureRedo = edit.redoSteps();
    }
    Applied a = applyCommand (c);
    if (undone > 0)
    {
        if (a.kind == Applied::Kind::refused) { for (std::size_t i = 0; i < undone; ++i) edit.redo(); }   // the gesture's state stands
        else if (a.kind == Applied::Kind::view) { edit.restoreRedo (gestureRedo); a.kind = Applied::Kind::recipe; }   // back where it began: no step, and Redo as it was
    }
    if (c.name == "undo" || c.name == "redo" || c.name == "history") { gestureName.clear(); gestureDepth.reset(); gestureRedo.reset(); }
    return a;
}

Applied EditorController::applyCommand (const Command& c)
{
    Applied a;
    const auto& r = edit.recipe();
    auto refused = [] (std::string why) { Applied x; x.kind = Applied::Kind::refused; x.errors.push_back (std::move (why)); return x; };
    auto kind = [] (Applied::Kind k) { Applied x; x.kind = k; return x; };

    if (c.name == "undo") return edit.undo() ? kind (Applied::Kind::recipe) : refused ("nothing to undo");
    if (c.name == "redo") return edit.redo() ? kind (Applied::Kind::recipe) : refused ("nothing to redo");
    if (c.name == "history")
    {
        const auto target = (std::size_t) std::max<std::int64_t> (0, c.a);
        bool moved = false;
        while (edit.undoDepth() > target && edit.undo()) moved = true;
        while (edit.undoDepth() < target && edit.redo()) moved = true;
        return kind (moved ? Applied::Kind::recipe : Applied::Kind::view);
    }
    if (c.name == "region")
    {
        const auto s = std::min (c.a, c.b), e = std::max (c.a, c.b);
        auto x = applyEdit (label ("Region " + groupedNumber (s) + " " + kDash + " " + groupedNumber (e)), [&]
        {
            // keep every intermediate state valid: move the marker that makes room first
            if (s >= r.region.endFrame) { auto y = edit.setEndMarker (e); return y.ok() ? edit.setStartMarker (s) : y; }
            auto y = edit.setStartMarker (s);
            return y.ok() ? edit.setEndMarker (e) : y;
        });
        if (x.kind == Applied::Kind::recipe) savedRegion.reset();
        return x;
    }
    if (c.name == "slice-add") return applyEdit (label ("Add slice", groupedNumber (c.a)), [&] { return edit.addSlice (c.a); });
    if (c.name == "slice-move")   // a: where the marker is (when the drag began), b: where it goes
    {
        const auto& sl = edit.slices();
        const auto it = std::find (sl.begin(), sl.end(), c.a);
        if (it == sl.end()) return refused ("no slice starts at frame " + std::to_string (c.a));
        const auto index = (std::size_t) (it - sl.begin());
        return applyEdit (label ("Move slice " + std::to_string (index + 2), groupedNumber (c.b)), [&] { return edit.moveSlice (index, c.b); });
    }
    if (c.name == "slice-remove")
    {
        const auto& sl = edit.slices();
        const auto it = std::find (sl.begin(), sl.end(), c.a);
        if (it == sl.end()) return refused ("no slice starts at frame " + std::to_string (c.a) + " (the region start cannot be removed)");
        const auto index = (std::size_t) (it - sl.begin());
        return applyEdit (label ("Remove slice", groupedNumber (c.a)), [&] { return edit.removeSlice (index); });
    }
    if (c.name == "slices-detected")
    {
        // the engine slices (D-40; rule 4: markers the user placed and markers with slices stay): b is the
        // window's method (0 Transients, 1 Beat grid, 2 Equal), a the window's slice count (Equal keeps it),
        // text the sensitivity 0..100 (Transients). The window's own frames are not used.
        static const char* methods[] = { "transients", "beat grid", "equal" };
        if (c.b < 0 || c.b > 2) return refused ("unknown slicing method " + std::to_string (c.b));
        SliceDetection d;
        if (c.b == 0)
        {
            d.method = SliceDetection::Method::onsets;
            if (! c.text.empty())
            {
                try { d.onsets.sensitivity = std::clamp (std::stod (c.text) / 100.0, 0.0, 1.0); }
                catch (const std::exception&) { return refused ("sensitivity \"" + c.text + "\" is not a number"); }
            }
        }
        else if (c.b == 1)
        {
            d.method = SliceDetection::Method::beatGrid;
            const auto bpm = beatGridTempo();
            if (! bpm) return refused ("the beat grid needs the sample's tempo: the library has none for it and the recipe sets none");
            d.bpm = *bpm;
        }
        else
        {
            d.method = SliceDetection::Method::equal;
            d.count = (int) std::clamp<std::int64_t> (c.a, 1, 4096);
        }
        EditResult why;
        const auto planned = edit.plannedSlices (d, why);
        if (! why.ok())
        {
            Applied x;
            x.kind = Applied::Kind::refused;
            for (const auto& e : why.errors) x.errors.push_back (e.message);
            return x;
        }
        return applyEdit (label ("Detect " + std::to_string (planned.size() + 1) + " slices", methods[c.b]), [&] { return edit.applySlices (d); });
    }
    if (c.name == "stage") return stage (c.text, c.a != 0);
    for (const char* p : { "fade-in", "fade-out", "gain", "eq-band", "eq-band-remove", "width", "vintage", "filter", "transient" })
        if (c.name == p) return parameter (c);
    if (c.name == "pitch")
    {
        double cents = 0;
        try { cents = c.text.empty() ? 0.0 : std::stod (c.text); }
        catch (const std::exception&) { return refused ("cents \"" + c.text + "\" is not a number"); }
        std::string t = "Pitch " + signedInt (c.a) + " st";
        if (cents != 0) t += " " + fixed (cents, 0, true) + " ct";
        auto x = applyEdit (label (t, lower (std::string (toString (r.pitch.mode)))), [&] { return edit.setTranspose (c.a, cents); });
        if (x.kind != Applied::Kind::refused && pitchBypassed) { pitchBypassed = false; savedPitch.reset(); x.kind = Applied::Kind::recipe; }
        return x;
    }
    if (c.name == "pitch-mode")
    {
        if (c.a != 0) return refused ("pitch shift keeping the length or the formants is not implemented in renderer " + std::string (render::rendererVersion));
        return applyEdit (label ("Pitch mode", "repitch"), [&] { return edit.setPitchMode (PitchMode::repitch); });
    }
    if (c.name == "time-mode" || c.name == "time-set") return time (c);
    if (c.name == "effect")
    {
        if (c.b < 0 || (std::size_t) c.b >= r.effects.size()) return refused ("no such effect");
        const auto i = (std::size_t) c.b;
        const auto name = describe (r.effects[i]).first;
        const bool on = c.a != 0;
        if (on)
        {
            if (const auto why = withoutControls (r.effects[i]); ! why.empty() && r.effects[i].bypass) return refused (why);
            if (const auto own = refusalsOf (r.effects[i], r, options); ! own.empty()) return refused (own[0]);
        }
        else if (! r.effects[i].bypass && (std::holds_alternative<FilterParams> (r.effects[i].params) || std::holds_alternative<TransientParams> (r.effects[i].params)))
        {
            // Review 11: a stage this version cannot render fails closed. Switched off here, the edit would sound, and not as it was made
            if (const auto own = refusalsOf (r.effects[i], r, options); ! own.empty()) return refused ("The " + lower (name) + " is not switched off here: this version cannot render it (" + own[0] + "). The edit is kept as it was saved.");
        }
        return applyEdit (label (on ? name + " on" : "Bypass " + lower (name)), [&] { return edit.setEffectBypass (i, ! on); });
    }
    if (c.name == "effect-move")
    {
        if (c.a < 0 || c.b < 0 || (std::size_t) c.a >= r.effects.size() || (std::size_t) c.b >= r.effects.size()) return refused ("no such effect");
        const auto name = describe (r.effects[(std::size_t) c.a]).first;
        return applyEdit (label ("Move " + lower (name)), [&] { return edit.moveEffect ((std::size_t) c.a, (std::size_t) c.b); });
    }
    if (c.name == "effect-add")
    {
        Effect e;
        e.id = newUuid();
        if (c.text == "Equaliser") { e.algorithm = dsp::eqMethod; e.params = EqParams { EqPhase::minimum, {} }; }
        else if (c.text == "Stereo width") { e.algorithm = dsp::widthMethod; e.params = StereoWidthParams { 1.0, std::nullopt }; }
        else if (c.text == "Vintage sampler") { e.algorithm = dsp::vintageMethod; e.params = VintageSamplerParams { SamplerMachine::sp1200, 0.0, 1.0 }; }
        else if (c.text == "Filter") { e.algorithm = dsp::svfMethod; e.params = FilterParams {}; e.bypass = true; }        // switched off: a filter always changes the sound (D-75, 4)
        else if (c.text == "Transient shaper" && shaperHasControls) { e.algorithm = dsp::transientMethod; e.params = TransientParams { 0, 0, 0.5 }; }      // on, and changes nothing
        else return refused ("\"" + c.text + "\" cannot be added: the editor has controls for the equaliser, stereo width, the filter, " + std::string (shaperHasControls ? "the transient shaper " : "") + "and the vintage sampler's measured styles only");
        return applyEdit (label (c.text == "Transient shaper" ? "Add shaper" : "Add " + lower (c.text)), [&] { return edit.addEffect (std::move (e)); });
    }
    static const char* viewOnly[] = { "view-tab", "lanes", "snap", "playhead", "slice-select", "follow", "keys-mode", "note-names" };
    for (const char* v : viewOnly) if (c.name == v) return kind (Applied::Kind::view);
    static const char* hostOnly[] = { "save", "save-as", "render", "export", "close", "version", "save-variation", "audition", "play", "stop", "loop",
                                      "note-on", "note-off", "play-slice", "copy-as", "name", "collection", "slices-to-virtual" };
    for (const char* h : hostOnly) if (c.name == h) return kind (Applied::Kind::host);
    return a;
}

std::vector<EditorController::SwitchOff> EditorController::switchesOff (const Command& c) const
{
    std::vector<SwitchOff> out;
    // the step from one recipe to the next, when it is that one switch and nothing else
    const auto look = [&] (const Recipe& from, const Recipe& to)
    {
        for (std::size_t i = 0; i < from.effects.size(); ++i)
        {
            const auto& e = from.effects[i];
            if (e.bypass || withoutControls (e).empty() || ! refusalsOf (e, from, options).empty()) continue;
            auto off = from;
            off.effects[i].bypass = true;
            if (off == to) out.push_back ({ lower (describe (e).first), recipeHash (from), recipeHash (to) });
        }
    };
    if (c.name == "effect" && c.a == 0 && c.b >= 0 && (std::size_t) c.b < edit.recipe().effects.size())
    {
        auto to = edit.recipe();
        to.effects[(std::size_t) c.b].bypass = true;
        look (edit.recipe(), to);
    }
    const auto depth = (std::int64_t) edit.undoDepth();
    const std::size_t steps = c.name == "redo" ? 1 : c.name == "history" && c.a > depth ? (std::size_t) (c.a - depth) : 0;
    if (steps > 0)
    {
        auto from = edit.recipe();
        for (auto& to : edit.redoRecipes (steps)) { look (from, to); from = std::move (to); }
    }
    return out;
}

std::string EditorController::stageWarnedOf (const Command& c) const
{
    for (const auto& s : switchesOff (c))
        if (c.name == "effect" || confirmedOffs.count ({ s.from, s.to }) == 0) return s.stage;      // the switch itself is a new command, and always asked about
    return {};
}

std::string EditorController::warningBefore (const Command& c) const
{
    const auto name = stageWarnedOf (c);
    if (name.empty()) return {};
    return "The " + name + " has no controls in this version, so its switch cannot switch it on again.\n\nUndo brings it back, and so does an earlier version of this edit that was saved with it. Its settings are kept.";
}

void EditorController::confirmed (const Command& c)
{
    for (const auto& s : switchesOff (c)) confirmedOffs.insert ({ s.from, s.to });
}

EditorView EditorController::view() const
{
    const Recipe& r = edit.recipe();
    EditorView v;

    // history: the opened state, the undo steps (oldest first), the redo steps (next first)
    v.history.push_back ({ opened, edit.isModified() || edit.undoDepth() > 0 ? "opened" : "saved" });
    for (const auto& l : edit.undoLabels()) v.history.push_back (splitLabel (l));
    v.historyCurrent = (int) edit.undoDepth();
    for (const auto& l : edit.redoLabels()) v.history.push_back ({ splitLabel (l).first, "redo" });
    if (v.historyCurrent > 0) v.history[(std::size_t) v.historyCurrent].second = "now";
    v.undoLabel = splitLabel (edit.undoLabel()).first;
    v.redoLabel = splitLabel (edit.redoLabel()).first;
    v.modified = edit.isModified();

    // recipe, render key, refusals
    v.recipeId = recipeHash (r);
    v.refusals = plainMessages (render::checkRenderable (r, options), r);
    if (info.pcmHash != r.source.audioHash) v.refusals.push_back ("the source PCM (" + info.pcmHash + ") is not the recipe's (" + r.source.audioHash + ")");
    const render::FileRenderer renderer ({}, options);
    if (const auto key = renderer.keyFor (info, r, defaultSettings())) v.renderKey = contracts::renderKeyDigest (*key);
    else v.renderKey = "none (does not render)";

    // marks
    v.regionStart = r.region.startFrame;
    v.regionEnd = r.region.endFrame;
    v.slices.push_back (r.region.startFrame);
    for (auto s : edit.slices()) if (s > r.region.startFrame && s < r.region.endFrame) v.slices.push_back (s);
    v.sourceBpm = beatGridTempo().value_or (0.0);
    if (r.loop.enabled && r.loop.startFrame && r.loop.endFrame) v.loop = std::make_pair (*r.loop.startFrame, *r.loop.endFrame);
    const std::int64_t outN = render::outputFrames (r);
    auto span = [&] (std::int64_t a, std::int64_t b) -> std::optional<std::pair<std::int64_t, std::int64_t>>
    {
        const auto x = render::outputToSourceBoundary (r, a), y = render::outputToSourceBoundary (r, b);
        if (! x || ! y) return std::nullopt;
        return std::make_pair (std::min (*x, *y), std::max (*x, *y));
    };
    if (r.envelope.fadeIn.frames > 0 && r.envelope.fadeIn.frames <= outN) v.fadeIn = span (0, r.envelope.fadeIn.frames);
    if (r.envelope.fadeOut.frames > 0 && r.envelope.fadeOut.frames <= outN)
    {
        v.fadeOut = span (outN - r.envelope.fadeOut.frames, outN);
        v.fadeOutLabel = "Fade out " + ms (r.envelope.fadeOut.frames, r.source.sampleRate);
    }

    // stages 1-4
    const bool whole = r.region.startFrame == 0 && r.region.endFrame == r.source.frames;
    const std::string channels = r.source.channels == 2 ? "stereo" : r.source.channels == 1 ? "mono" : std::to_string (r.source.channels) + " channels";
    v.stagesBefore.push_back ({ "1", "Source", info.pcmHash == r.source.audioHash ? sourceNote : std::string ("changed: not the recipe's audio"), true, false, {} });
    v.stagesBefore.push_back ({ "2", "Region", whole ? "whole file" : groupedNumber (r.region.startFrame) + " " + kDash + " " + groupedNumber (r.region.endFrame),
                                ! whole, true, {} });
    v.stagesBefore.push_back ({ "3", "DC removal", r.region.dcRemove.value_or (false) ? "region mean" : kNone, r.region.dcRemove.value_or (false), true,
                                options.enableProposedMethods ? std::string() : std::string ("DC removal (tg.dc-remove/1) is defined but not yet reviewed") });
    v.stagesBefore.push_back ({ "3b", "Channels", r.channels.mode == ChannelMode::preserve ? channels + " as recorded" : std::string (toString (r.channels.mode)), true, false, {} });
    v.stagesBefore.push_back ({ "4", "Reverse", r.region.reverse ? "reversed" : kNone, r.region.reverse, true, {} });

    // pitch and time
    v.pitchOn = ! pitchBypassed;
    if (pitchBypassed && savedPitch) { v.semitones = savedPitch->first; v.cents = savedPitch->second; }
    else { v.semitones = r.pitch.transposeSemitones; v.cents = r.pitch.fineCents; }
    v.pitchMode = r.pitch.mode == PitchMode::repitch ? 0 : r.pitch.mode == PitchMode::shift ? 1 : 2;
    if (r.pitch.mode != PitchMode::repitch)
        v.pitchUnavailable = "pitch shift keeping the length is not implemented in renderer " + std::string (render::rendererVersion);
    v.timeOn = r.time.mode != TimeMode::none;
    if (v.timeOn)
    {
        switch (r.time.algorithm.value_or (TimeAlgorithm::transparent))
        {
            case TimeAlgorithm::transparent: v.timeMode = 0; break;
            default: v.timeMode = 3; break;
        }
        if (! akaiIndex (r.time)) v.timeUnavailable = "this time stretch (stage 5b) is not implemented in renderer " + std::string (render::rendererVersion);
    }
    v.tempoFrom = r.time.sourceBpm.value_or (0);
    v.tempoTo = r.time.targetBpm.value_or (0);
    if (const auto mode = akaiIndex (r.time))
    {
        v.akaiMode = *mode;
        v.akaiCycle = r.time.akai ? r.time.akai->cycleLength.value_or (0) : 0;
        v.timeRatio = render::timeRatio (r);
        v.tempoFrom = beatGridTempo().value_or (0);
        if (r.time.mode != TimeMode::bpmSync) v.tempoTo = v.tempoFrom * render::timelineRatio (r);
        Recipe without = r;
        without.time = Time {};
        v.secondsBefore = (double) render::outputFrames (without) / (double) r.source.sampleRate;
        v.secondsAfter = (double) outN / (double) r.source.sampleRate;
    }
    v.transients = r.time.transientPreserve.value_or (true);

    // effects: each one's refusal is what the renderer says about it alone (on), beyond the rest of the recipe
    Recipe base = r;
    base.effects.clear();
    const auto without = messages (render::checkRenderable (base, options));
    for (const auto& e : r.effects)
    {
        EffectView ev;
        ev.type = std::string (e.type());
        std::tie (ev.name, ev.detail) = describe (e);
        ev.bypassed = e.bypass;
        Recipe probe = base;
        probe.effects = { e };
        probe.effects[0].bypass = false;
        std::vector<std::string> own;
        for (const auto& m : messages (render::checkRenderable (probe, options)))
            if (std::find (without.begin(), without.end(), m) == without.end()) own.push_back (m);
        ev.unavailable = joined (own);
        ev.withoutControls = withoutControls (e);
        if (const auto* eq = std::get_if<EqParams> (&e.params)) ev.bands = eq->bands;
        if (const auto* w = std::get_if<StereoWidthParams> (&e.params)) ev.width = w->width;
        if (const auto* vs = std::get_if<VintageSamplerParams> (&e.params)) ev.vintage = EffectView::Vintage { std::string (toString (vs->machine)), vs->drive, vs->mix };
        if (const auto* f = std::get_if<FilterParams> (&e.params)) ev.filter = EffectView::Filter { std::string (toString (f->shape)), f->cutoffHz, f->resonance, (int) f->slopeDbOct };
        if (const auto* t = std::get_if<TransientParams> (&e.params)) ev.shaper = EffectView::Shaper { t->attackDb, t->sustainDb, t->speed.value_or (0.5) };
        // editable: an eq, a stereo width, a filter or a shaper with controls that renders; a vintage sampler of tg.vintage/1 (an unmeasured style can be changed to a measured one)
        ev.editable = (ev.unavailable.empty() && (ev.width.has_value() || std::holds_alternative<EqParams> (e.params) || ev.filter.has_value() || (ev.shaper.has_value() && shaperHasControls)))
                      || (ev.vintage.has_value() && e.algorithm == dsp::vintageMethod);
        v.effects.push_back (std::move (ev));
    }

    // stages 7-10
    const auto& lp = r.loop;
    std::string loopText = kNone;
    if (lp.enabled && lp.startFrame && lp.endFrame)
    {
        loopText = std::string (lp.mode.value_or (LoopMode::forward) == LoopMode::pingPong ? "ping-pong" : "forward") + kDot + groupedNumber (*lp.startFrame) + " " + kDash + " " + groupedNumber (*lp.endFrame)
                 + kDot + (lp.crossfadeFrames.value_or (0) > 0 ? "crossfade " + groupedNumber (*lp.crossfadeFrames) + " fr" : std::string ("no crossfade"));
    }
    v.stagesAfter.push_back ({ "7", "Loop", loopText, lp.enabled, true, {} });
    const auto& env = r.envelope;
    std::string fades;
    const auto rate = r.source.sampleRate;
    if (env.fadeIn.frames > 0) fades += "in " + ms (env.fadeIn.frames, rate) + kDot + groupedNumber (env.fadeIn.frames) + " fr" + kDot + curveName (env.fadeIn.curve);
    if (env.fadeOut.frames > 0) fades += (fades.empty() ? "" : kDot) + "out " + ms (env.fadeOut.frames, rate) + kDot + groupedNumber (env.fadeOut.frames) + " fr" + kDot + curveName (env.fadeOut.curve);
    v.stagesAfter.push_back ({ "8", "Fades", fades.empty() ? kNone : fades, ! fades.empty(), true, {} });
    v.stagesAfter.push_back ({ "9", "Gain", fixed (r.level.gainDb, 1, true) + " dB", r.level.gainDb != 0, true, {} });
    const auto& nm = r.level.normalise;
    std::string norm = kNone;
    switch (nm.mode)
    {
        case NormaliseMode::none: break;
        case NormaliseMode::peak: norm = "peak " + fixed (nm.target.value_or (0), 1) + " dBFS"; break;
        case NormaliseMode::truePeak: norm = "true peak " + fixed (nm.target.value_or (0), 1) + " dBTP"; break;
        case NormaliseMode::loudness: norm = "loudness " + fixed (nm.target.value_or (0), 1) + " LUFS"; break;
    }
    v.stagesAfter.push_back ({ "10", "Normalise", norm, nm.mode != NormaliseMode::none, true, {} });

    // the parameter controls' values
    v.fadeInValue = { env.fadeIn.frames, std::string (toString (env.fadeIn.curve)), env.fadeIn.shape };
    v.fadeOutValue = { env.fadeOut.frames, std::string (toString (env.fadeOut.curve)), env.fadeOut.shape };
    v.gainDb = r.level.gainDb;
    v.outputFrames = outN;
    v.sampleRate = (double) r.source.sampleRate;
    return v;
}

Applied EditorController::openRecipe (recipe::Recipe r, const std::string& stepLabel)
{
    gestureName.clear();
    gestureDepth.reset();
    auto a = applyEdit (label (stepLabel), [&] { return edit.replaceRecipe (std::move (r), stepLabel); });
    if (a.kind == Applied::Kind::recipe)
    {
        savedRegion.reset(); savedPitch.reset(); savedLoop.reset(); savedTime.reset(); savedFades.reset(); savedGain.reset(); savedNormalise.reset();
        pitchBypassed = false;
    }
    return a;
}

Result<render::RenderedAudio> EditorController::renderForAudition (render::CancelCheck cancelled) const
{
    return render::renderAudio (*source, edit.recipe(), options, cancelled);
}

} // namespace sv::editor
