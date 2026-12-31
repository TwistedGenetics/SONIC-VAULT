// Recipe -> canonical JSON (recipe-canonical/1) and the recipe hash.
#include "sv/recipe/NumberText.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/core/Hash.h"
#include "EnumNames.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <type_traits>
#include <variant>

namespace sv::recipe {

namespace {

// As Python's json.dumps(ensure_ascii=False): escape '"', '\\', and U+0000..U+001F (\b \f \n \r \t
// short forms, others \u00xx in lower-case hex); everything else is written as UTF-8.
std::string str (std::string_view s)
{
    std::string o = "\"";
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\b': o += "\\b"; break;
            case '\f': o += "\\f"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf (b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char) c;
        }
    }
    return o + "\"";
}

std::string num (double x)
{
    const std::string t = canonicalNumber (x);
    return t.empty() ? "null" : t;
}
std::string integer (std::int64_t x) { return canonicalInteger (x); }
std::string boolean (bool b) { return b ? "true" : "false"; }
template <typename E> std::string enumeration (E e) { return str (detail::name (e)); }

/** Object with keys sorted by code point when written (byte order of UTF-8 is code point order). */
class Obj
{
public:
    Obj& add (std::string_view key, std::string value) { m.emplace_back (key, std::move (value)); return *this; }
    template <typename T, typename F>
    Obj& opt (std::string_view key, const std::optional<T>& v, F&& f) { if (v) add (key, f (*v)); return *this; }
    std::string text()
    {
        std::sort (m.begin(), m.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        std::string o = "{";
        for (std::size_t i = 0; i < m.size(); ++i)
        {
            if (i) o += ',';
            o += str (m[i].first);
            o += ':';
            o += m[i].second;
        }
        return o + "}";
    }
private:
    std::vector<std::pair<std::string_view, std::string>> m;
};

std::string fade (const Fade& f)
{
    return Obj().add ("frames", integer (f.frames)).add ("curve", enumeration (f.curve))
                .opt ("shape", f.shape, num).text();
}

std::string params (const EffectParams& p)
{
    return std::visit ([] (const auto& x) -> std::string
    {
        using T = std::decay_t<decltype (x)>;
        Obj o;
        if constexpr (std::is_same_v<T, FilterParams>)
            o.add ("shape", enumeration (x.shape)).add ("cutoff_hz", num (x.cutoffHz)).add ("resonance", num (x.resonance))
             .add ("slope_db_oct", integer (x.slopeDbOct));
        else if constexpr (std::is_same_v<T, EqParams>)
        {
            std::string bands = "[";
            for (std::size_t i = 0; i < x.bands.size(); ++i)
            {
                const auto& b = x.bands[i];
                if (i) bands += ',';
                bands += Obj().add ("kind", enumeration (b.kind)).add ("freq_hz", num (b.freqHz)).add ("gain_db", num (b.gainDb))
                              .add ("q", num (b.q)).text();
            }
            o.opt ("phase", x.phase, [] (EqPhase e) { return enumeration (e); }).add ("bands", bands + "]");
        }
        else if constexpr (std::is_same_v<T, CompressorParams>)
            o.add ("threshold_db", num (x.thresholdDb)).add ("ratio", num (x.ratio)).add ("attack_ms", num (x.attackMs))
             .add ("release_ms", num (x.releaseMs)).add ("knee_db", num (x.kneeDb)).add ("makeup_db", num (x.makeupDb))
             .opt ("detector", x.detector, [] (Detector e) { return enumeration (e); })
             .opt ("stereo_link", x.stereoLink, boolean).opt ("lookahead_ms", x.lookaheadMs, num);
        else if constexpr (std::is_same_v<T, SaturationParams>)
            o.add ("model", enumeration (x.model)).add ("drive_db", num (x.driveDb)).add ("mix", num (x.mix))
             .add ("output_db", num (x.outputDb)).add ("oversampling", integer (x.oversampling));
        else if constexpr (std::is_same_v<T, SoftClipParams>)
            o.add ("ceiling_dbfs", num (x.ceilingDbfs)).add ("knee", num (x.knee)).add ("oversampling", integer (x.oversampling));
        else if constexpr (std::is_same_v<T, TransientParams>)
            o.add ("attack_db", num (x.attackDb)).add ("sustain_db", num (x.sustainDb)).opt ("speed", x.speed, num);
        else if constexpr (std::is_same_v<T, StereoWidthParams>)
            o.add ("width", num (x.width)).opt ("bass_mono_hz", x.bassMonoHz, num);
        else
            o.add ("machine", enumeration (x.machine)).add ("drive", num (x.drive)).add ("mix", num (x.mix));
        return o.text();
    }, p);
}

} // namespace

std::string canonicalJson (const Recipe& r)
{
    Obj top;
    top.add ("format", str (r.format)).add ("schema_version", str (r.schemaVersion));

    top.add ("engine", Obj().add ("render_version", str (r.engine.renderVersion))
                            .add ("algorithms", Obj().add ("resampler", str (r.engine.algorithms.resampler))
                                                     .opt ("stretcher", r.engine.algorithms.stretcher, [] (const std::string& s) { return str (s); })
                                                     .opt ("fft", r.engine.algorithms.fft, [] (const std::string& s) { return str (s); })
                                                     .text())
                            .text());

    top.add ("source", Obj().add ("sample_uuid", str (r.source.sampleUuid)).add ("audio_hash", str (r.source.audioHash))
                            .add ("sample_rate", integer (r.source.sampleRate)).add ("channels", integer (r.source.channels))
                            .add ("frames", integer (r.source.frames)).text());

    top.add ("region", Obj().add ("start_frame", integer (r.region.startFrame)).add ("end_frame", integer (r.region.endFrame))
                            .add ("reverse", boolean (r.region.reverse)).opt ("dc_remove", r.region.dcRemove, boolean).text());

    top.add ("channels", Obj().add ("mode", enumeration (r.channels.mode))
                              .opt ("invert_polarity", r.channels.invertPolarity, [] (const std::vector<bool>& v)
                              {
                                  std::string a = "[";
                                  for (std::size_t i = 0; i < v.size(); ++i) { if (i) a += ','; a += boolean (v[i]); }
                                  return a + "]";
                              }).text());

    {
        Obj p;
        if (r.pitch.rootNote.present)
            p.add ("root_note", r.pitch.rootNote.value ? Obj().add ("midi", integer (r.pitch.rootNote.value->midi))
                                                              .add ("source", enumeration (r.pitch.rootNote.value->source)).text()
                                                       : std::string ("null"));
        if (r.pitch.targetNote.present)
            p.add ("target_note", r.pitch.targetNote.value ? integer (*r.pitch.targetNote.value) : std::string ("null"));
        p.add ("transpose_semitones", integer (r.pitch.transposeSemitones)).add ("fine_cents", num (r.pitch.fineCents))
         .add ("mode", enumeration (r.pitch.mode));
        top.add ("pitch", p.text());
    }

    {
        Obj t;
        t.add ("mode", enumeration (r.time.mode)).opt ("ratio", r.time.ratio, num).opt ("source_bpm", r.time.sourceBpm, num)
         .opt ("target_bpm", r.time.targetBpm, num).opt ("target_frames", r.time.targetFrames, integer)
         .opt ("algorithm", r.time.algorithm, [] (TimeAlgorithm e) { return enumeration (e); })
         .opt ("transient_preserve", r.time.transientPreserve, boolean)
         .opt ("tail", r.time.tail, [] (SliceTail e) { return enumeration (e); })
         .opt ("slice_points", r.time.slicePoints, [] (const std::vector<std::int64_t>& v)
         {
             std::string a = "[";
             for (std::size_t i = 0; i < v.size(); ++i) { if (i) a += ','; a += integer (v[i]); }
             return a + "]";
         })
         .opt ("akai", r.time.akai, [] (const AkaiParams& a)
         {
             return Obj().opt ("cycle_length", a.cycleLength, integer).opt ("cycle_freq", a.cycleFreq, integer).text();
         });
        top.add ("time", t.text());
    }

    {
        std::string fx = "[";
        for (std::size_t i = 0; i < r.effects.size(); ++i)
        {
            const auto& e = r.effects[i];
            if (i) fx += ',';
            fx += Obj().add ("id", str (e.id)).add ("type", str (e.type())).add ("bypass", boolean (e.bypass))
                       .add ("algorithm", str (e.algorithm)).opt ("label", e.label, [] (const std::string& s) { return str (s); })
                       .add ("params", params (e.params)).text();
        }
        top.add ("effects", fx + "]");
    }

    top.add ("loop", Obj().add ("enabled", boolean (r.loop.enabled)).opt ("start_frame", r.loop.startFrame, integer)
                          .opt ("end_frame", r.loop.endFrame, integer)
                          .opt ("mode", r.loop.mode, [] (LoopMode e) { return enumeration (e); })
                          .opt ("crossfade_frames", r.loop.crossfadeFrames, integer)
                          .opt ("crossfade_curve", r.loop.crossfadeCurve, [] (Curve e) { return enumeration (e); }).text());

    {
        Obj env;
        env.add ("fade_in", fade (r.envelope.fadeIn)).add ("fade_out", fade (r.envelope.fadeOut));
        if (r.envelope.amp.present)
        {
            if (! r.envelope.amp.value) env.add ("amp", "null");
            else
            {
                const auto& a = *r.envelope.amp.value;
                env.add ("amp", Obj().add ("attack_ms", num (a.attackMs)).add ("hold_ms", num (a.holdMs)).add ("decay_ms", num (a.decayMs))
                                     .add ("sustain", num (a.sustain)).add ("release_ms", num (a.releaseMs))
                                     .opt ("note_length_ms", a.noteLengthMs, num).text());
            }
        }
        top.add ("envelope", env.text());
    }

    top.add ("level", Obj().add ("gain_db", num (r.level.gainDb))
                           .add ("normalise", Obj().add ("mode", enumeration (r.level.normalise.mode))
                                                   .opt ("target", r.level.normalise.target, num)
                                                   .opt ("ceiling_dbtp", r.level.normalise.ceilingDbtp, num).text())
                           .text());

    top.opt ("metadata_out", r.metadataOut, [] (const MetadataOut& m)
    {
        return Obj().opt ("write_root_note", m.writeRootNote, boolean).opt ("write_loop_points", m.writeLoopPoints, boolean)
                    .opt ("write_tempo", m.writeTempo, boolean).text();
    });
    return top.text();
}

std::array<std::uint8_t, 32> recipeHashBytes (const Recipe& r)
{
    const std::string c = canonicalJson (r);
    Sha256 h;
    h.update (c.data(), c.size());
    return h.digest();
}

std::string recipeHash (const Recipe& r)
{
    const auto d = recipeHashBytes (r);
    return toHex (d.data(), d.size());
}

} // namespace sv::recipe
