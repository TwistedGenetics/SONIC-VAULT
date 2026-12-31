// JSON -> Recipe. Shape rules only (types, required and unknown members, enumerations); value rules
// are in Validate.cpp so recipes built in code are checked by the same code.
#include "sv/recipe/NumberText.h"
#include "sv/recipe/RecipeIO.h"
#include "EnumNames.h"
#include "StrictJson.h"

namespace sv::recipe {

namespace {

using detail::JNode;

struct Ctx
{
    std::vector<Diagnostic> errors;
    void error (std::string path, std::string message) { errors.push_back ({ std::move (path), std::move (message) }); }
};

std::string typeError (std::string_view expected, const JNode& n)
{
    return "must be " + std::string (expected) + " (found " + detail::kindName (n.kind) + ")";
}

class Obj
{
public:
    Obj (const JNode* n, std::string path, Ctx& c) : node (n), base (std::move (path)), ctx (c)
    {
        if (node && node->kind != JNode::Kind::object) { ctx.error (base, typeError ("an object", *node)); node = nullptr; }
    }
    bool valid() const { return node != nullptr; }
    std::string at (std::string_view key) const { return base + "/" + std::string (key); }

    const JNode* member (std::string_view key, bool required)
    {
        if (! node) return nullptr;
        used.push_back (key);
        for (auto& [k, v] : node->members) if (k == key) return &v;
        if (required) ctx.error (at (key), "required member is missing");
        return nullptr;
    }
    /** Reports members that were never asked for (additionalProperties: false). */
    void finish()
    {
        if (! node) return;
        for (auto& [k, v] : node->members)
        {
            bool known = false;
            for (auto u : used) if (u == k) { known = true; break; }
            if (! known) ctx.error (at (k), "unknown member (the schema does not allow it)");
        }
    }

    std::optional<std::string> str (std::string_view key, bool required)
    {
        const JNode* n = member (key, required);
        if (! n) return std::nullopt;
        if (n->kind != JNode::Kind::string) { ctx.error (at (key), typeError ("a string", *n)); return std::nullopt; }
        return n->text;
    }
    std::optional<bool> boolean (std::string_view key, bool required)
    {
        const JNode* n = member (key, required);
        if (! n) return std::nullopt;
        if (n->kind != JNode::Kind::boolean) { ctx.error (at (key), typeError ("true or false", *n)); return std::nullopt; }
        return n->boolean;
    }
    std::optional<std::int64_t> integer (std::string_view key, bool required)
    {
        const JNode* n = member (key, required);
        return n ? integerOf (*n, at (key)) : std::nullopt;
    }
    std::optional<double> number (std::string_view key, bool required)
    {
        const JNode* n = member (key, required);
        if (! n) return std::nullopt;
        if (n->kind != JNode::Kind::number) { ctx.error (at (key), typeError ("a number", *n)); return std::nullopt; }
        const auto d = parseDouble (n->text);
        if (! d) { ctx.error (at (key), "number out of range"); return std::nullopt; }
        return *d == 0 ? 0.0 : *d;   // -0 is 0
    }
    template <typename E>
    std::optional<E> enumeration (std::string_view key, bool required)
    {
        const JNode* n = member (key, required);
        return n ? enumOf<E> (*n, at (key)) : std::nullopt;
    }

    std::optional<std::int64_t> integerOf (const JNode& n, const std::string& path)
    {
        if (n.kind != JNode::Kind::number) { ctx.error (path, typeError ("an integer", n)); return std::nullopt; }
        const auto v = parseInteger (n.text);
        if (! v) ctx.error (path, "must be an integer (found " + n.text + ")");
        return v;
    }
    template <typename E>
    std::optional<E> enumOf (const JNode& n, const std::string& path)
    {
        if (n.kind != JNode::Kind::string) { ctx.error (path, typeError ("a string", n)); return std::nullopt; }
        const auto e = detail::fromName<E> (n.text);
        if (! e)
        {
            std::string allowed;
            for (auto v : detail::Names<E>::v) allowed += (allowed.empty() ? "" : ", ") + std::string (v);
            ctx.error (path, "\"" + n.text + "\" is not one of: " + allowed);
        }
        return e;
    }

    Ctx& context() { return ctx; }

private:
    const JNode* node;
    std::string base;
    Ctx& ctx;
    std::vector<std::string_view> used;
};

template <typename T>
void take (T& dst, const std::optional<T>& v) { if (v) dst = *v; }

void readEngine (Obj& top, Recipe& r)
{
    Obj o (top.member ("engine", true), "/engine", top.context());
    if (! o.valid()) return;
    take (r.engine.renderVersion, o.str ("render_version", true));
    Obj a (o.member ("algorithms", true), "/engine/algorithms", top.context());
    if (a.valid())
    {
        take (r.engine.algorithms.resampler, a.str ("resampler", true));
        r.engine.algorithms.stretcher = a.str ("stretcher", false);
        r.engine.algorithms.fft = a.str ("fft", false);
        a.finish();
    }
    o.finish();
}

void readSource (Obj& top, Recipe& r)
{
    Obj o (top.member ("source", true), "/source", top.context());
    if (! o.valid()) return;
    take (r.source.sampleUuid, o.str ("sample_uuid", true));
    take (r.source.audioHash, o.str ("audio_hash", true));
    take (r.source.sampleRate, o.integer ("sample_rate", true));
    take (r.source.channels, o.integer ("channels", true));
    take (r.source.frames, o.integer ("frames", true));
    o.finish();
}

void readRegion (Obj& top, Recipe& r)
{
    Obj o (top.member ("region", true), "/region", top.context());
    if (! o.valid()) return;
    take (r.region.startFrame, o.integer ("start_frame", true));
    take (r.region.endFrame, o.integer ("end_frame", true));
    take (r.region.reverse, o.boolean ("reverse", true));
    r.region.dcRemove = o.boolean ("dc_remove", false);
    o.finish();
}

void readChannels (Obj& top, Recipe& r)
{
    Obj o (top.member ("channels", true), "/channels", top.context());
    if (! o.valid()) return;
    take (r.channels.mode, o.enumeration<ChannelMode> ("mode", true));
    if (const JNode* n = o.member ("invert_polarity", false))
    {
        if (n->kind != JNode::Kind::array) o.context().error ("/channels/invert_polarity", typeError ("an array", *n));
        else
        {
            std::vector<bool> v;
            for (std::size_t i = 0; i < n->items.size(); ++i)
            {
                const JNode& b = n->items[i];
                if (b.kind != JNode::Kind::boolean) o.context().error ("/channels/invert_polarity/" + std::to_string (i), typeError ("true or false", b));
                else v.push_back (b.boolean);
            }
            r.channels.invertPolarity = std::move (v);
        }
    }
    o.finish();
}

void readPitch (Obj& top, Recipe& r)
{
    Obj o (top.member ("pitch", true), "/pitch", top.context());
    if (! o.valid()) return;
    if (const JNode* n = o.member ("root_note", false))
    {
        if (n->kind == JNode::Kind::null) r.pitch.rootNote = Nullable<RootNote>::null();
        else if (n->kind != JNode::Kind::object) o.context().error ("/pitch/root_note", typeError ("an object or null", *n));
        else
        {
            Obj rn (n, "/pitch/root_note", o.context());
            RootNote v;
            take (v.midi, rn.integer ("midi", true));
            take (v.source, rn.enumeration<RootSource> ("source", true));
            rn.finish();
            r.pitch.rootNote = Nullable<RootNote>::of (v);
        }
    }
    if (const JNode* n = o.member ("target_note", false))
    {
        if (n->kind == JNode::Kind::null) r.pitch.targetNote = Nullable<std::int64_t>::null();
        else if (n->kind != JNode::Kind::number) o.context().error ("/pitch/target_note", typeError ("an integer or null", *n));
        else if (auto v = o.integerOf (*n, "/pitch/target_note")) r.pitch.targetNote = Nullable<std::int64_t>::of (*v);
    }
    take (r.pitch.transposeSemitones, o.integer ("transpose_semitones", true));
    take (r.pitch.fineCents, o.number ("fine_cents", true));
    take (r.pitch.mode, o.enumeration<PitchMode> ("mode", true));
    o.finish();
}

void readTime (Obj& top, Recipe& r)
{
    Obj o (top.member ("time", true), "/time", top.context());
    if (! o.valid()) return;
    take (r.time.mode, o.enumeration<TimeMode> ("mode", true));
    r.time.ratio = o.number ("ratio", false);
    r.time.sourceBpm = o.number ("source_bpm", false);
    r.time.targetBpm = o.number ("target_bpm", false);
    r.time.targetFrames = o.integer ("target_frames", false);
    r.time.algorithm = o.enumeration<TimeAlgorithm> ("algorithm", false);
    r.time.transientPreserve = o.boolean ("transient_preserve", false);
    if (const JNode* n = o.member ("akai", false))
    {
        Obj a (n, "/time/akai", o.context());
        if (a.valid())
        {
            AkaiParams p;
            p.cycleLength = a.integer ("cycle_length", false);
            p.cycleFreq = a.integer ("cycle_freq", false);
            a.finish();
            r.time.akai = p;
        }
    }
    // schema 1.1 (validate() refuses them in a 1.0 recipe)
    r.time.tail = o.enumeration<SliceTail> ("tail", false);
    if (const JNode* n = o.member ("slice_points", false))
    {
        if (n->kind != JNode::Kind::array) o.context().error ("/time/slice_points", typeError ("an array", *n));
        else
        {
            std::vector<std::int64_t> v;
            for (std::size_t i = 0; i < n->items.size(); ++i)
                if (const auto p = o.integerOf (n->items[i], "/time/slice_points/" + std::to_string (i))) v.push_back (*p);
            r.time.slicePoints = std::move (v);
        }
    }
    o.finish();
}

EffectParams readParams (std::size_t type, Obj& p)
{
    switch (type)
    {
        case 0:
        {
            FilterParams v;
            take (v.shape, p.enumeration<FilterShape> ("shape", true));
            take (v.cutoffHz, p.number ("cutoff_hz", true));
            take (v.resonance, p.number ("resonance", true));
            take (v.slopeDbOct, p.integer ("slope_db_oct", true));
            return v;
        }
        case 1:
        {
            EqParams v;
            v.phase = p.enumeration<EqPhase> ("phase", false);
            if (const JNode* n = p.member ("bands", true))
            {
                if (n->kind != JNode::Kind::array) p.context().error (p.at ("bands"), typeError ("an array", *n));
                else for (std::size_t i = 0; i < n->items.size(); ++i)
                {
                    Obj b (&n->items[i], p.at ("bands") + "/" + std::to_string (i), p.context());
                    if (! b.valid()) continue;
                    EqBand band;
                    take (band.kind, b.enumeration<EqBandKind> ("kind", true));
                    take (band.freqHz, b.number ("freq_hz", true));
                    take (band.gainDb, b.number ("gain_db", true));
                    take (band.q, b.number ("q", true));
                    b.finish();
                    v.bands.push_back (band);
                }
            }
            return v;
        }
        case 2:
        {
            CompressorParams v;
            take (v.thresholdDb, p.number ("threshold_db", true));
            take (v.ratio, p.number ("ratio", true));
            take (v.attackMs, p.number ("attack_ms", true));
            take (v.releaseMs, p.number ("release_ms", true));
            take (v.kneeDb, p.number ("knee_db", true));
            take (v.makeupDb, p.number ("makeup_db", true));
            v.detector = p.enumeration<Detector> ("detector", false);
            v.stereoLink = p.boolean ("stereo_link", false);
            v.lookaheadMs = p.number ("lookahead_ms", false);
            return v;
        }
        case 3:
        {
            SaturationParams v;
            take (v.model, p.enumeration<SaturationModel> ("model", true));
            take (v.driveDb, p.number ("drive_db", true));
            take (v.mix, p.number ("mix", true));
            take (v.outputDb, p.number ("output_db", true));
            take (v.oversampling, p.integer ("oversampling", true));
            return v;
        }
        case 4:
        {
            SoftClipParams v;
            take (v.ceilingDbfs, p.number ("ceiling_dbfs", true));
            take (v.knee, p.number ("knee", true));
            take (v.oversampling, p.integer ("oversampling", true));
            return v;
        }
        case 5:
        {
            TransientParams v;
            take (v.attackDb, p.number ("attack_db", true));
            take (v.sustainDb, p.number ("sustain_db", true));
            v.speed = p.number ("speed", false);
            return v;
        }
        case 6:
        {
            StereoWidthParams v;
            take (v.width, p.number ("width", true));
            v.bassMonoHz = p.number ("bass_mono_hz", false);
            return v;
        }
        default:
        {
            VintageSamplerParams v;
            take (v.machine, p.enumeration<SamplerMachine> ("machine", true));
            take (v.drive, p.number ("drive", true));
            take (v.mix, p.number ("mix", true));
            return v;
        }
    }
}

void readEffects (Obj& top, Recipe& r)
{
    const JNode* n = top.member ("effects", true);
    if (! n) return;
    if (n->kind != JNode::Kind::array) { top.context().error ("/effects", typeError ("an array", *n)); return; }
    for (std::size_t i = 0; i < n->items.size(); ++i)
    {
        const std::string path = "/effects/" + std::to_string (i);
        Obj o (&n->items[i], path, top.context());
        if (! o.valid()) continue;
        const auto type = o.str ("type", true);
        std::size_t typeIndex = detail::effectTypes.size();
        if (type)
            for (std::size_t k = 0; k < detail::effectTypes.size(); ++k)
                if (detail::effectTypes[k] == *type) typeIndex = k;
        if (type && typeIndex == detail::effectTypes.size())
            o.context().error (path + "/type", "unknown effect type \"" + *type + "\"");
        Effect e;
        take (e.id, o.str ("id", true));
        take (e.bypass, o.boolean ("bypass", true));
        take (e.algorithm, o.str ("algorithm", true));
        e.label = o.str ("label", false);
        const JNode* pn = o.member ("params", true);
        if (pn && typeIndex < detail::effectTypes.size())
        {
            Obj p (pn, path + "/params", o.context());
            if (p.valid())
            {
                e.params = readParams (typeIndex, p);
                p.finish();
            }
        }
        o.finish();
        r.effects.push_back (std::move (e));
    }
}

void readLoop (Obj& top, Recipe& r)
{
    Obj o (top.member ("loop", true), "/loop", top.context());
    if (! o.valid()) return;
    take (r.loop.enabled, o.boolean ("enabled", true));
    r.loop.startFrame = o.integer ("start_frame", false);
    r.loop.endFrame = o.integer ("end_frame", false);
    r.loop.mode = o.enumeration<LoopMode> ("mode", false);
    r.loop.crossfadeFrames = o.integer ("crossfade_frames", false);
    r.loop.crossfadeCurve = o.enumeration<Curve> ("crossfade_curve", false);
    o.finish();
}

void readFade (Obj& env, std::string_view key, Fade& f)
{
    Obj o (env.member (key, true), "/envelope/" + std::string (key), env.context());
    if (! o.valid()) return;
    take (f.frames, o.integer ("frames", true));
    take (f.curve, o.enumeration<Curve> ("curve", true));
    f.shape = o.number ("shape", false);
    o.finish();
}

void readEnvelope (Obj& top, Recipe& r)
{
    Obj o (top.member ("envelope", true), "/envelope", top.context());
    if (! o.valid()) return;
    readFade (o, "fade_in", r.envelope.fadeIn);
    readFade (o, "fade_out", r.envelope.fadeOut);
    if (const JNode* n = o.member ("amp", false))
    {
        if (n->kind == JNode::Kind::null) r.envelope.amp = Nullable<AmpEnvelope>::null();
        else
        {
            Obj a (n, "/envelope/amp", o.context());
            if (a.valid())
            {
                AmpEnvelope v;
                take (v.attackMs, a.number ("attack_ms", true));
                take (v.holdMs, a.number ("hold_ms", true));
                take (v.decayMs, a.number ("decay_ms", true));
                take (v.sustain, a.number ("sustain", true));
                take (v.releaseMs, a.number ("release_ms", true));
                v.noteLengthMs = a.number ("note_length_ms", false);
                a.finish();
                r.envelope.amp = Nullable<AmpEnvelope>::of (v);
            }
        }
    }
    o.finish();
}

void readLevel (Obj& top, Recipe& r)
{
    Obj o (top.member ("level", true), "/level", top.context());
    if (! o.valid()) return;
    take (r.level.gainDb, o.number ("gain_db", true));
    Obj n (o.member ("normalise", true), "/level/normalise", o.context());
    if (n.valid())
    {
        take (r.level.normalise.mode, n.enumeration<NormaliseMode> ("mode", true));
        r.level.normalise.target = n.number ("target", false);
        r.level.normalise.ceilingDbtp = n.number ("ceiling_dbtp", false);
        n.finish();
    }
    o.finish();
}

void readMetadataOut (Obj& top, Recipe& r)
{
    const JNode* n = top.member ("metadata_out", false);
    if (! n) return;
    Obj o (n, "/metadata_out", top.context());
    if (! o.valid()) return;
    MetadataOut m;
    m.writeRootNote = o.boolean ("write_root_note", false);
    m.writeLoopPoints = o.boolean ("write_loop_points", false);
    m.writeTempo = o.boolean ("write_tempo", false);
    o.finish();
    r.metadataOut = m;
}

} // namespace

ParseResult parse (std::string_view json)
{
    ParseResult result;
    JNode root;
    detail::JError jerr;
    if (! detail::parseStrict (json, root, jerr))
    {
        result.errors.push_back ({ "", "not valid JSON: " + jerr.message + " at byte " + std::to_string (jerr.offset) });
        return result;
    }
    Ctx ctx;
    Obj top (&root, "", ctx);
    if (! top.valid()) { result.errors = std::move (ctx.errors); return result; }

    Recipe r;
    take (r.format, top.str ("format", true));
    if (auto v = top.str ("schema_version", true))
    {
        r.schemaVersion = *v;
        switch (schemaVersionSupport (*v))
        {
            case VersionSupport::unsupportedMajor:
                result.errors.push_back ({ "/schema_version", "recipe schema " + *v + " is not readable by this build (it reads 1.x, writes "
                                                              + std::string (currentSchemaVersion) + "); a migration is needed" });
                return result;
            case VersionSupport::newerMinor:
                result.warnings.push_back ({ "/schema_version", "written with schema " + *v + ", newer than this build's "
                                                                + std::string (currentSchemaVersion) });
                break;
            default: break;
        }
    }
    readEngine (top, r);
    readSource (top, r);
    readRegion (top, r);
    readChannels (top, r);
    readPitch (top, r);
    readTime (top, r);
    readEffects (top, r);
    readLoop (top, r);
    readEnvelope (top, r);
    readLevel (top, r);
    readMetadataOut (top, r);
    top.finish();

    if (! ctx.errors.empty()) { result.errors = std::move (ctx.errors); return result; }
    result.errors = validate (r);
    if (result.errors.empty()) result.recipe = std::move (r);
    return result;
}

} // namespace sv::recipe
