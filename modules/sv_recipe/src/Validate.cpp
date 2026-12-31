// Value rules of recipe.schema.json and the semantic rules of doc 09 §4, on the model.
#include "sv/recipe/RecipeIO.h"
#include "sv/recipe/NumberText.h"
#include "EnumNames.h"
#include "StrictJson.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <type_traits>
#include <variant>

namespace sv::recipe {

namespace {

struct V
{
    std::vector<Diagnostic> out;
    void error (std::string path, std::string message) { out.push_back ({ std::move (path), std::move (message) }); }

    void finite (const std::string& path, double x)
    {
        if (! std::isfinite (x)) error (path, "must be a finite number");
    }
    void range (const std::string& path, double x, double lo, double hi)
    {
        if (! std::isfinite (x)) { error (path, "must be a finite number"); return; }
        if (x < lo) error (path, canonicalNumber (x) + " is less than the minimum " + canonicalNumber (lo));
        else if (x > hi) error (path, canonicalNumber (x) + " is greater than the maximum " + canonicalNumber (hi));
    }
    void irange (const std::string& path, std::int64_t x, std::int64_t lo, std::int64_t hi)
    {
        if (x < lo) error (path, std::to_string (x) + " is less than the minimum " + std::to_string (lo));
        else if (x > hi) error (path, std::to_string (x) + " is greater than the maximum " + std::to_string (hi));
    }
    void imin (const std::string& path, std::int64_t x, std::int64_t lo)
    {
        if (x < lo) error (path, std::to_string (x) + " is less than the minimum " + std::to_string (lo));
    }
    void oneOf (const std::string& path, std::int64_t x, std::initializer_list<std::int64_t> allowed)
    {
        for (auto a : allowed) if (a == x) return;
        std::string list;
        for (auto a : allowed) list += (list.empty() ? "" : ", ") + std::to_string (a);
        error (path, std::to_string (x) + " is not one of: " + list);
    }
    void pattern (const std::string& path, const std::string& s, bool ok, std::string_view what)
    {
        if (! detail::isValidUtf8 (s)) error (path, "is not valid UTF-8");
        else if (! ok) error (path, "\"" + s + "\" is not " + std::string (what));
    }
};

bool isDigit (char c) { return c >= '0' && c <= '9'; }
bool isLowerHex (char c) { return isDigit (c) || (c >= 'a' && c <= 'f'); }

// ^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$
bool isUuid (std::string_view s)
{
    if (s.size() != 36) return false;
    for (std::size_t i = 0; i < 36; ++i)
    {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? s[i] != '-' : ! isLowerHex (s[i])) return false;
    }
    return true;
}

// ^xxh3-128:[0-9a-f]{32}$
bool isAudioHash (std::string_view s)
{
    constexpr std::string_view prefix = "xxh3-128:";
    if (s.size() != prefix.size() + 32 || s.substr (0, prefix.size()) != prefix) return false;
    for (char c : s.substr (prefix.size())) if (! isLowerHex (c)) return false;
    return true;
}

// [0-9]+ at s[i]; advances i
bool digits (std::string_view s, std::size_t& i)
{
    const std::size_t start = i;
    while (i < s.size() && isDigit (s[i])) ++i;
    return i > start;
}

// ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$
bool isSemver (std::string_view s)
{
    std::size_t i = 0;
    for (int k = 0; k < 3; ++k)
    {
        if (! digits (s, i)) return false;
        if (k < 2) { if (i >= s.size() || s[i] != '.') return false; ++i; }
    }
    if (i == s.size()) return true;
    if (s[i] != '-' || i + 1 >= s.size()) return false;
    for (++i; i < s.size(); ++i)
    {
        const char c = s[i];
        if (! (isDigit (c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.')) return false;
    }
    return true;
}

// ^1\.[0-9]+\.[0-9]+$
bool isSchemaVersion1 (std::string_view s)
{
    if (s.size() < 2 || s[0] != '1' || s[1] != '.') return false;
    std::size_t i = 2;
    if (! digits (s, i) || i >= s.size() || s[i] != '.') return false;
    ++i;
    return digits (s, i) && i == s.size();
}

// ^[a-z0-9_.-]+/[0-9]+(\.[0-9]+)*$
bool isAlgorithmId (std::string_view s)
{
    const auto slash = s.find ('/');
    if (slash == std::string_view::npos || slash == 0) return false;
    for (char c : s.substr (0, slash))
        if (! ((c >= 'a' && c <= 'z') || isDigit (c) || c == '_' || c == '.' || c == '-')) return false;
    std::size_t i = slash + 1;
    if (! digits (s, i)) return false;
    while (i < s.size())
    {
        if (s[i] != '.') return false;
        ++i;
        if (! digits (s, i)) return false;
    }
    return true;
}

void checkEffectParams (V& v, const std::string& p, const Effect& e)
{
    std::visit ([&] (const auto& x)
    {
        using T = std::decay_t<decltype (x)>;
        if constexpr (std::is_same_v<T, FilterParams>)
        {
            v.range (p + "/cutoff_hz", x.cutoffHz, 10, 30000);
            v.range (p + "/resonance", x.resonance, 0, 1);
            v.oneOf (p + "/slope_db_oct", x.slopeDbOct, { 6, 12, 18, 24, 36, 48 });
        }
        else if constexpr (std::is_same_v<T, EqParams>)
        {
            if (x.bands.size() > 8) v.error (p + "/bands", "has " + std::to_string (x.bands.size()) + " bands; at most 8 are allowed");
            for (std::size_t i = 0; i < x.bands.size(); ++i)
            {
                const std::string b = p + "/bands/" + std::to_string (i);
                v.range (b + "/freq_hz", x.bands[i].freqHz, 10, 30000);
                v.range (b + "/gain_db", x.bands[i].gainDb, -36, 36);
                v.range (b + "/q", x.bands[i].q, 0.05, 40);
            }
        }
        else if constexpr (std::is_same_v<T, CompressorParams>)
        {
            v.range (p + "/threshold_db", x.thresholdDb, -80, 0);
            v.range (p + "/ratio", x.ratio, 1, 100);
            v.range (p + "/attack_ms", x.attackMs, 0, 500);
            v.range (p + "/release_ms", x.releaseMs, 1, 5000);
            v.range (p + "/knee_db", x.kneeDb, 0, 24);
            v.range (p + "/makeup_db", x.makeupDb, -24, 48);
            if (x.lookaheadMs) v.range (p + "/lookahead_ms", *x.lookaheadMs, 0, 20);
        }
        else if constexpr (std::is_same_v<T, SaturationParams>)
        {
            v.range (p + "/drive_db", x.driveDb, 0, 48);
            v.range (p + "/mix", x.mix, 0, 1);
            v.range (p + "/output_db", x.outputDb, -48, 12);
            v.oneOf (p + "/oversampling", x.oversampling, { 1, 2, 4, 8 });
        }
        else if constexpr (std::is_same_v<T, SoftClipParams>)
        {
            v.range (p + "/ceiling_dbfs", x.ceilingDbfs, -24, 0);
            v.range (p + "/knee", x.knee, 0, 1);
            v.oneOf (p + "/oversampling", x.oversampling, { 1, 2, 4, 8 });
        }
        else if constexpr (std::is_same_v<T, TransientParams>)
        {
            v.range (p + "/attack_db", x.attackDb, -24, 24);
            v.range (p + "/sustain_db", x.sustainDb, -24, 24);
            if (x.speed) v.range (p + "/speed", *x.speed, 0, 1);
        }
        else if constexpr (std::is_same_v<T, StereoWidthParams>)
        {
            v.range (p + "/width", x.width, 0, 2);
            if (x.bassMonoHz) v.range (p + "/bass_mono_hz", *x.bassMonoHz, 0, 500);
        }
        else
        {
            v.range (p + "/drive", x.drive, 0, 1);
            v.range (p + "/mix", x.mix, 0, 1);
        }
    }, e.params);
}

void checkFade (V& v, const std::string& p, const Fade& f)
{
    v.imin (p + "/frames", f.frames, 0);
    if (f.shape) v.range (p + "/shape", *f.shape, -1, 1);
}

} // namespace

std::vector<Diagnostic> validate (const Recipe& r)
{
    V v;
    // ---- schema value rules
    if (r.format != formatId) v.error ("/format", "must be \"" + std::string (formatId) + "\"");
    v.pattern ("/schema_version", r.schemaVersion, isSchemaVersion1 (r.schemaVersion), "a 1.x.y schema version");
    v.pattern ("/engine/render_version", r.engine.renderVersion, isSemver (r.engine.renderVersion), "a semantic version");
    v.pattern ("/engine/algorithms/resampler", r.engine.algorithms.resampler, isAlgorithmId (r.engine.algorithms.resampler), "an algorithm id (name/version)");
    if (r.engine.algorithms.stretcher)
        v.pattern ("/engine/algorithms/stretcher", *r.engine.algorithms.stretcher, isAlgorithmId (*r.engine.algorithms.stretcher), "an algorithm id (name/version)");
    if (r.engine.algorithms.fft)
        v.pattern ("/engine/algorithms/fft", *r.engine.algorithms.fft, isAlgorithmId (*r.engine.algorithms.fft), "an algorithm id (name/version)");

    v.pattern ("/source/sample_uuid", r.source.sampleUuid, isUuid (r.source.sampleUuid), "a lower-case UUID");
    v.pattern ("/source/audio_hash", r.source.audioHash, isAudioHash (r.source.audioHash), "xxh3-128: followed by 32 lower-case hex digits");
    v.irange ("/source/sample_rate", r.source.sampleRate, 1000, 768000);
    v.irange ("/source/channels", r.source.channels, 1, 8);
    v.imin ("/source/frames", r.source.frames, 1);

    v.imin ("/region/start_frame", r.region.startFrame, 0);
    v.imin ("/region/end_frame", r.region.endFrame, 1);

    if (r.channels.invertPolarity && r.channels.invertPolarity->size() > 8)
        v.error ("/channels/invert_polarity", "has " + std::to_string (r.channels.invertPolarity->size()) + " entries; at most 8 are allowed");

    if (r.pitch.rootNote.hasValue()) v.irange ("/pitch/root_note/midi", r.pitch.rootNote.value->midi, 0, 127);
    if (r.pitch.targetNote.hasValue()) v.irange ("/pitch/target_note", *r.pitch.targetNote.value, 0, 127);
    v.irange ("/pitch/transpose_semitones", r.pitch.transposeSemitones, -48, 48);
    v.range ("/pitch/fine_cents", r.pitch.fineCents, -100, 100);

    if (r.time.ratio)
    {
        const double x = *r.time.ratio;
        if (! std::isfinite (x)) v.error ("/time/ratio", "must be a finite number");
        else if (x <= 0.05) v.error ("/time/ratio", canonicalNumber (x) + " must be greater than 0.05");
        else if (x > 20) v.error ("/time/ratio", canonicalNumber (x) + " is greater than the maximum 20.0");
    }
    if (r.time.sourceBpm) v.range ("/time/source_bpm", *r.time.sourceBpm, 20, 999);
    if (r.time.targetBpm) v.range ("/time/target_bpm", *r.time.targetBpm, 20, 999);
    if (r.time.targetFrames) v.imin ("/time/target_frames", *r.time.targetFrames, 1);
    if (r.time.akai)
    {
        if (r.time.akai->cycleLength) v.irange ("/time/akai/cycle_length", *r.time.akai->cycleLength, 20, 2000);
        if (r.time.akai->cycleFreq) v.irange ("/time/akai/cycle_freq", *r.time.akai->cycleFreq, 0, 2050);
    }

    if (r.effects.size() > 32) v.error ("/effects", "has " + std::to_string (r.effects.size()) + " stages; at most 32 are allowed");
    for (std::size_t i = 0; i < r.effects.size(); ++i)
    {
        const auto& e = r.effects[i];
        const std::string p = "/effects/" + std::to_string (i);
        v.pattern (p + "/id", e.id, isUuid (e.id), "a lower-case UUID");
        v.pattern (p + "/algorithm", e.algorithm, isAlgorithmId (e.algorithm), "an algorithm id (name/version)");
        if (e.label)
        {
            if (! detail::isValidUtf8 (*e.label)) v.error (p + "/label", "is not valid UTF-8");
            else if (detail::codePointCount (*e.label) > 64) v.error (p + "/label", "is longer than 64 characters");
        }
        checkEffectParams (v, p + "/params", e);
    }

    if (r.loop.startFrame) v.imin ("/loop/start_frame", *r.loop.startFrame, 0);
    if (r.loop.endFrame) v.imin ("/loop/end_frame", *r.loop.endFrame, 1);
    if (r.loop.crossfadeFrames) v.imin ("/loop/crossfade_frames", *r.loop.crossfadeFrames, 0);

    checkFade (v, "/envelope/fade_in", r.envelope.fadeIn);
    checkFade (v, "/envelope/fade_out", r.envelope.fadeOut);
    if (r.envelope.amp.hasValue())
    {
        const auto& a = *r.envelope.amp.value;
        v.range ("/envelope/amp/attack_ms", a.attackMs, 0, 60000);
        v.range ("/envelope/amp/hold_ms", a.holdMs, 0, 60000);
        v.range ("/envelope/amp/decay_ms", a.decayMs, 0, 60000);
        v.range ("/envelope/amp/sustain", a.sustain, 0, 1);
        v.range ("/envelope/amp/release_ms", a.releaseMs, 0, 60000);
        if (a.noteLengthMs)
        {
            v.finite ("/envelope/amp/note_length_ms", *a.noteLengthMs);
            if (std::isfinite (*a.noteLengthMs) && *a.noteLengthMs < 0) v.error ("/envelope/amp/note_length_ms", "must not be negative");
        }
    }

    v.range ("/level/gain_db", r.level.gainDb, -96, 48);
    if (r.level.normalise.target) v.range ("/level/normalise/target", *r.level.normalise.target, -70, 0);
    if (r.level.normalise.ceilingDbtp) v.range ("/level/normalise/ceiling_dbtp", *r.level.normalise.ceilingDbtp, -20, 0);

    // ---- semantic rules (doc 09 §4), as tools/phase0/check_schemas.py states them
    const auto& reg = r.region;
    if (! (0 <= reg.startFrame && reg.startFrame < reg.endFrame && reg.endFrame <= r.source.frames))
        v.error ("/region", "region " + std::to_string (reg.startFrame) + ".." + std::to_string (reg.endFrame)
                            + " must satisfy 0 <= start < end <= source frames (" + std::to_string (r.source.frames) + ")");
    if (r.pitch.rootNote.hasValue() && r.pitch.targetNote.hasValue()
        && *r.pitch.targetNote.value - r.pitch.rootNote.value->midi != r.pitch.transposeSemitones)
        v.error ("/pitch/target_note", "target_note - root_note.midi must equal transpose_semitones");
    if (r.pitch.targetNote.hasValue() && ! r.pitch.rootNote.hasValue())
        v.error ("/pitch/target_note", "target_note needs a root_note");
    switch (r.time.mode)
    {
        case TimeMode::ratio: if (! r.time.ratio) v.error ("/time/ratio", "time mode ratio needs ratio"); break;
        case TimeMode::bpmSync:
            if (! r.time.sourceBpm) v.error ("/time/source_bpm", "time mode bpm_sync needs source_bpm");
            if (! r.time.targetBpm) v.error ("/time/target_bpm", "time mode bpm_sync needs target_bpm");
            break;
        case TimeMode::fitFrames: if (! r.time.targetFrames) v.error ("/time/target_frames", "time mode fit_frames needs target_frames"); break;
        case TimeMode::none: break;
    }
    // schema 1.1 (ADR-0041): slices, exactly in a recipe of that version
    const auto version = parseSchemaVersion (r.schemaVersion);
    const bool sliced = r.time.algorithm == TimeAlgorithm::slices;
    if (usesSchema11 (r) && version && version->major == 1 && version->minor < 1)
        v.error ("/schema_version", "break to tempo by slices needs schema 1.1.0");
    if (! usesSchema11 (r) && version && version->major == 1 && version->minor == 1)
        v.error ("/schema_version", "schema 1.1 is only for recipes that use slices; this one is 1.0.0");
    if (! sliced && r.time.slicePoints) v.error ("/time/slice_points", "slice_points are only for the algorithm slices");
    if (! sliced && r.time.tail) v.error ("/time/tail", "tail is only for the algorithm slices");
    if (sliced)
    {
        if (r.time.mode != TimeMode::ratio && r.time.mode != TimeMode::bpmSync) v.error ("/time/mode", "slices need time mode ratio or bpm_sync");
        if (! r.time.tail) v.error ("/time/tail", "slices need tail (gap or repeat)");
        const auto method = r.engine.algorithms.stretcher.value_or ("");
        if (method != slicesMethod && method != slicesMethod2)
            v.error ("/engine/algorithms/stretcher", "slices need the method " + std::string (slicesMethod) + " or " + std::string (slicesMethod2));
        if (method == slicesMethod2 && r.time.tail == SliceTail::repeat)
            v.error ("/time/tail", std::string (slicesMethod2) + " has the tail gap only");
        auto unused = [&] (bool there, const char* path) { if (there) v.error (path, "is not used with slices and must be absent"); };
        unused (r.time.akai.has_value(), "/time/akai");
        unused (r.time.transientPreserve.has_value(), "/time/transient_preserve");
        unused (r.time.targetFrames.has_value(), "/time/target_frames");
        unused (r.time.mode == TimeMode::bpmSync && r.time.ratio.has_value(), "/time/ratio");
        unused (r.time.mode == TimeMode::ratio && r.time.sourceBpm.has_value(), "/time/source_bpm");
        unused (r.time.mode == TimeMode::ratio && r.time.targetBpm.has_value(), "/time/target_bpm");
        if (! r.time.slicePoints) v.error ("/time/slice_points", "slices need slice_points");
        else
        {
            const auto& p = *r.time.slicePoints;
            if (p.size() < 2) v.error ("/time/slice_points", "has " + std::to_string (p.size()) + " points; the region start and at least one marker are needed");
            else if (p.size() > maxSlicePoints) v.error ("/time/slice_points", "has " + std::to_string (p.size()) + " points; at most " + std::to_string (maxSlicePoints) + " are allowed");
            else if (p[0] != reg.startFrame)
                v.error ("/time/slice_points/0", "the first slice point (" + std::to_string (p[0]) + ") must be the region start (" + std::to_string (reg.startFrame)
                                                 + "); the crop was changed after the slices were set");
            for (std::size_t i = 1; i < p.size() && p.size() <= maxSlicePoints; ++i)
                if (p[i] <= p[i - 1] || p[i] >= reg.endFrame)
                {
                    v.error ("/time/slice_points/" + std::to_string (i), p[i] == p[i - 1] ? "is the same frame as the point before it"
                                                                         : p[i] < p[i - 1] ? "is before the point in front of it" : "is not inside the region");
                    break;
                }
        }
    }
    std::set<std::string> ids;
    for (std::size_t i = 0; i < r.effects.size(); ++i)
        if (! ids.insert (r.effects[i].id).second) v.error ("/effects/" + std::to_string (i) + "/id", "duplicate stage id " + r.effects[i].id);
    const auto& lp = r.loop;
    if (lp.enabled)
    {
        if (! lp.startFrame || ! lp.endFrame) v.error ("/loop", "an enabled loop needs start_frame and end_frame");
        else if (! (reg.startFrame <= *lp.startFrame && *lp.startFrame < *lp.endFrame && *lp.endFrame <= reg.endFrame))
            v.error ("/loop", "loop points must satisfy region.start <= start < end <= region.end");
        else
        {
            const std::int64_t xf = lp.crossfadeFrames.value_or (0);
            const std::int64_t room = std::min (*lp.startFrame - reg.startFrame, (*lp.endFrame - *lp.startFrame) / 2);
            if (xf > 0 && xf > room)
                v.error ("/loop/crossfade_frames", "crossfade longer than the audio before the loop start or half the loop");
        }
    }
    return v.out;
}

} // namespace sv::recipe
