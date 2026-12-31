#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "EnumNames.h"
#include <charconv>

namespace sv::recipe {

std::string_view Effect::type() const { return detail::effectTypes[params.index()]; }

std::string_view toString (Curve e) { return detail::name (e); }
std::string_view toString (ChannelMode e) { return detail::name (e); }
std::string_view toString (RootSource e) { return detail::name (e); }
std::string_view toString (PitchMode e) { return detail::name (e); }
std::string_view toString (TimeMode e) { return detail::name (e); }
std::string_view toString (TimeAlgorithm e) { return detail::name (e); }
std::string_view toString (SliceTail e) { return detail::name (e); }
std::string_view toString (LoopMode e) { return detail::name (e); }
std::string_view toString (NormaliseMode e) { return detail::name (e); }
std::string_view toString (FilterShape e) { return detail::name (e); }
std::string_view toString (EqBandKind e) { return detail::name (e); }
std::string_view toString (EqPhase e) { return detail::name (e); }
std::string_view toString (Detector e) { return detail::name (e); }
std::string_view toString (SaturationModel e) { return detail::name (e); }
std::string_view toString (SamplerMachine e) { return detail::name (e); }

Recipe makeNeutral (const SourceDescription& s, std::string_view renderVersion)
{
    Recipe r;
    r.engine.renderVersion = std::string (renderVersion);
    r.engine.algorithms.resampler = std::string (defaultResampler);
    r.source = { s.sampleUuid, s.audioHash, s.sampleRate, s.channels, s.frames };
    r.region = { 0, s.frames, false, false };
    r.channels.mode = ChannelMode::preserve;
    r.pitch.rootNote = Nullable<RootNote>::null();
    r.pitch.targetNote = Nullable<std::int64_t>::null();
    r.pitch.transposeSemitones = 0;
    r.pitch.fineCents = 0;
    r.pitch.mode = PitchMode::repitch;
    r.time.mode = TimeMode::none;
    r.loop.enabled = false;
    r.envelope.fadeIn = { 0, Curve::linear, std::nullopt };
    r.envelope.fadeOut = { 0, Curve::linear, std::nullopt };
    r.envelope.amp = Nullable<AmpEnvelope>::null();
    r.level.gainDb = 0;
    r.level.normalise.mode = NormaliseMode::none;
    r.metadataOut = MetadataOut { true, true, false };
    return r;
}

bool usesSchema11 (const Recipe& r)
{
    return r.time.algorithm == TimeAlgorithm::slices || r.time.slicePoints || r.time.tail;
}

void setSlices (Recipe& r, std::vector<std::int64_t> points, double sourceBpm, double targetBpm, SliceTail tail, std::string_view method)
{
    r.schemaVersion = std::string (slicesSchemaVersion);
    r.engine.algorithms.stretcher = std::string (method);
    r.time = {};
    r.time.mode = TimeMode::bpmSync;
    r.time.sourceBpm = sourceBpm;
    r.time.targetBpm = targetBpm;
    r.time.algorithm = TimeAlgorithm::slices;
    r.time.slicePoints = std::move (points);
    r.time.tail = tail;
}

void clearSlices (Recipe& r)
{
    if (! usesSchema11 (r)) return;
    r.schemaVersion = std::string (currentSchemaVersion);
    r.engine.algorithms.stretcher.reset();
    r.time = {};
}

std::vector<std::int64_t> slicePointsOf (const Region& region, const std::vector<std::int64_t>& markers)
{
    std::vector<std::int64_t> out { region.startFrame };
    for (const auto m : markers) if (m > region.startFrame && m < region.endFrame) out.push_back (m);
    return out;
}

std::optional<SchemaVersion> parseSchemaVersion (std::string_view t)
{
    SchemaVersion v;
    int* parts[3] = { &v.major, &v.minor, &v.patch };
    std::size_t i = 0;
    for (int k = 0; k < 3; ++k)
    {
        const std::size_t start = i;
        while (i < t.size() && t[i] >= '0' && t[i] <= '9') ++i;
        if (i == start || i - start > 6) return std::nullopt;
        std::from_chars (t.data() + start, t.data() + i, *parts[k]);
        if (k < 2) { if (i >= t.size() || t[i] != '.') return std::nullopt; ++i; }
    }
    if (i != t.size()) return std::nullopt;
    return v;
}

VersionSupport schemaVersionSupport (std::string_view t)
{
    const auto v = parseSchemaVersion (t);
    const auto cur = parseSchemaVersion (currentSchemaVersion);
    if (! v) return VersionSupport::malformed;
    if (t == slicesSchemaVersion) return VersionSupport::currentSlices;
    if (v->major != cur->major) return VersionSupport::unsupportedMajor;
    if (v->minor > cur->minor || (v->minor == cur->minor && v->patch > cur->patch)) return VersionSupport::newerMinor;
    if (v->minor == cur->minor && v->patch == cur->patch) return VersionSupport::current;
    return VersionSupport::olderMinor;
}

} // namespace sv::recipe
