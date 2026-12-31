#pragma once
// Processing recipe model (doc 09, schema/recipe.schema.json, schema 1.x). A recipe holds everything
// that affects the rendered audio and nothing else. It is a plain value: editing makes a new recipe
// (ADR-0003). No GUI, database, file or audio code here.
//
// Optional members keep the difference between "absent" and "present": a recipe read from storage
// and written again gives the same canonical bytes, so its hash never changes (doc 09 §5: a minor
// schema version may add optional members). Recipes made by this build are complete (makeNeutral):
// every member the renderer reads is explicit (doc 09 §1.3).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace sv::recipe {

inline constexpr std::string_view formatId = "tg.sonicvault.recipe";
/** The schema version of a recipe that uses nothing newer (every recipe the app writes); it reads every 1.x (doc 09 §5). */
inline constexpr std::string_view currentSchemaVersion = "1.0.0";
/** Schema 1.1 (ADR-0041): break to tempo by slices. A recipe has this version exactly when it uses it (usesSchema11), so
    every other recipe keeps its bytes and hash, and a 1.0 app refuses each 1.1 recipe it meets. */
inline constexpr std::string_view slicesSchemaVersion = "1.1.0";
/** THE SWITCH: whether the app may store recipes of schema 1.1. False until the lead turns it on after the compatibility
    gate (docs/research/editor/D67-B.md). Reading is always possible. Checked by editor::RecipeStore, the only writer. */
inline constexpr bool writeSchema11 = false;
/** Method version of this model, its validation and canonical form (method-version register). */
inline constexpr std::string_view methodVersion = "recipe/1.0.0";
/** Canonical serialisation used for the recipe hash. */
inline constexpr std::string_view canonicalFormVersion = "recipe-canonical/1";

/** A member that may be absent, JSON null, or a value (root_note, target_note, amp). */
template <typename T>
struct Nullable
{
    bool present = false;
    std::optional<T> value;
    static Nullable absent() { return {}; }
    static Nullable null() { Nullable n; n.present = true; return n; }
    static Nullable of (T v) { Nullable n; n.present = true; n.value = std::move (v); return n; }
    bool hasValue() const { return present && value.has_value(); }
    bool operator== (const Nullable&) const = default;
};

enum class Curve { linear, equalPower, exponential, logarithmic, sCurve };
enum class ChannelMode { preserve, monoSum, left, right, swap, mid, side, monoToStereo };
enum class RootSource { detected, embedded, filename, user };
enum class PitchMode { repitch, shift, shiftFormant };
enum class TimeMode { none, ratio, bpmSync, fitFrames };
enum class TimeAlgorithm { transparent, akaiClassic, akaiRevised, akaiHard, akaizer, slices };   // slices: schema 1.1
enum class SliceTail { gap, repeat };
enum class LoopMode { forward, pingPong };
enum class NormaliseMode { none, peak, truePeak, loudness };

struct Algorithms
{
    std::string resampler;                     // required, e.g. "tg.sinc.kaiser/1"
    std::optional<std::string> stretcher, fft;
    bool operator== (const Algorithms&) const = default;
};

struct Engine
{
    std::string renderVersion;                 // semver the recipe was authored with
    Algorithms algorithms;
    bool operator== (const Engine&) const = default;
};

struct Source
{
    std::string sampleUuid;                    // lower-case UUID
    std::string audioHash;                     // "xxh3-128:" + 32 hex digits, canonical PCM (sv-pcm-f32le/1)
    std::int64_t sampleRate = 0;
    std::int64_t channels = 0;
    std::int64_t frames = 0;
    bool operator== (const Source&) const = default;
};

/** Stage 2-4. Source frames; end is exclusive. */
struct Region
{
    std::int64_t startFrame = 0, endFrame = 0;
    bool reverse = false;
    std::optional<bool> dcRemove;
    bool operator== (const Region&) const = default;
};

struct Channels
{
    ChannelMode mode = ChannelMode::preserve;
    std::optional<std::vector<bool>> invertPolarity;
    bool operator== (const Channels&) const = default;
};

struct RootNote
{
    std::int64_t midi = 0;
    RootSource source = RootSource::user;
    bool operator== (const RootNote&) const = default;
};

struct Pitch
{
    Nullable<RootNote> rootNote;
    Nullable<std::int64_t> targetNote;
    std::int64_t transposeSemitones = 0;
    double fineCents = 0;
    PitchMode mode = PitchMode::repitch;
    bool operator== (const Pitch&) const = default;
};

struct AkaiParams
{
    std::optional<std::int64_t> cycleLength, cycleFreq;
    bool operator== (const AkaiParams&) const = default;
};

struct Time
{
    TimeMode mode = TimeMode::none;
    std::optional<double> ratio, sourceBpm, targetBpm;
    std::optional<std::int64_t> targetFrames;
    std::optional<TimeAlgorithm> algorithm;
    std::optional<bool> transientPreserve;
    std::optional<AkaiParams> akai;
    // schema 1.1, with algorithm slices only (both required then)
    std::optional<std::vector<std::int64_t>> slicePoints;   // source frames at source.sample_rate; the first is region.start_frame
    std::optional<SliceTail> tail;
    bool operator== (const Time&) const = default;
};

// ---- stage 6 effects (params per type; the renderer of this build does not process them yet)
enum class FilterShape { highpass, lowpass, bandpass, notch };
struct FilterParams
{
    FilterShape shape = FilterShape::lowpass;
    double cutoffHz = 1000, resonance = 0;
    std::int64_t slopeDbOct = 12;              // 6, 12, 18, 24, 36 or 48
    bool operator== (const FilterParams&) const = default;
};

enum class EqBandKind { peak, lowShelf, highShelf, highpass, lowpass };
enum class EqPhase { minimum, linear };
struct EqBand
{
    EqBandKind kind = EqBandKind::peak;
    double freqHz = 1000, gainDb = 0, q = 0.707;
    bool operator== (const EqBand&) const = default;
};
struct EqParams
{
    std::optional<EqPhase> phase;
    std::vector<EqBand> bands;
    bool operator== (const EqParams&) const = default;
};

enum class Detector { peak, rms };
struct CompressorParams
{
    double thresholdDb = 0, ratio = 1, attackMs = 0, releaseMs = 1, kneeDb = 0, makeupDb = 0;
    std::optional<Detector> detector;
    std::optional<bool> stereoLink;
    std::optional<double> lookaheadMs;
    bool operator== (const CompressorParams&) const = default;
};

enum class SaturationModel { tanh, tape, tube, diode, fold };
struct SaturationParams
{
    SaturationModel model = SaturationModel::tanh;
    double driveDb = 0, mix = 1, outputDb = 0;
    std::int64_t oversampling = 1;             // 1, 2, 4 or 8
    bool operator== (const SaturationParams&) const = default;
};

struct SoftClipParams
{
    double ceilingDbfs = 0, knee = 0;
    std::int64_t oversampling = 1;
    bool operator== (const SoftClipParams&) const = default;
};

struct TransientParams
{
    double attackDb = 0, sustainDb = 0;
    std::optional<double> speed;
    bool operator== (const TransientParams&) const = default;
};

struct StereoWidthParams
{
    double width = 1;
    std::optional<double> bassMonoHz;
    bool operator== (const StereoWidthParams&) const = default;
};

enum class SamplerMachine { sp1200, mpc60, s950, s1000, amiga };
struct VintageSamplerParams
{
    SamplerMachine machine = SamplerMachine::sp1200;
    double drive = 0, mix = 1;
    bool operator== (const VintageSamplerParams&) const = default;
};

using EffectParams = std::variant<FilterParams, EqParams, CompressorParams, SaturationParams, SoftClipParams,
                                  TransientParams, StereoWidthParams, VintageSamplerParams>;

struct Effect
{
    std::string id;                            // UUID, unique within the chain
    bool bypass = false;
    std::string algorithm;                     // e.g. "tg.svf/1"
    std::optional<std::string> label;          // at most 64 characters
    EffectParams params;
    /** The schema's "type" value: "filter", "eq", ... */
    std::string_view type() const;
    bool operator== (const Effect&) const = default;
};

struct Loop
{
    bool enabled = false;
    std::optional<std::int64_t> startFrame, endFrame;   // source frames, end exclusive
    std::optional<LoopMode> mode;
    std::optional<std::int64_t> crossfadeFrames;
    std::optional<Curve> crossfadeCurve;
    bool operator== (const Loop&) const = default;
};

/** Stage 8. Frames are output frames. */
struct Fade
{
    std::int64_t frames = 0;
    Curve curve = Curve::linear;
    std::optional<double> shape;               // -1..1, exponential/logarithmic tension
    bool operator== (const Fade&) const = default;
};

struct AmpEnvelope
{
    double attackMs = 0, holdMs = 0, decayMs = 0, sustain = 1, releaseMs = 0;
    std::optional<double> noteLengthMs;
    bool operator== (const AmpEnvelope&) const = default;
};

struct Envelope
{
    Fade fadeIn, fadeOut;
    Nullable<AmpEnvelope> amp;
    bool operator== (const Envelope&) const = default;
};

struct Normalise
{
    NormaliseMode mode = NormaliseMode::none;
    std::optional<double> target;              // dBFS (peak), dBTP (true peak) or LUFS (loudness)
    std::optional<double> ceilingDbtp;
    bool operator== (const Normalise&) const = default;
};

struct Level
{
    double gainDb = 0;
    Normalise normalise;
    bool operator== (const Level&) const = default;
};

struct MetadataOut
{
    std::optional<bool> writeRootNote, writeLoopPoints, writeTempo;
    bool operator== (const MetadataOut&) const = default;
};

struct Recipe
{
    std::string format { formatId };
    std::string schemaVersion { currentSchemaVersion };
    Engine engine;
    Source source;
    Region region;
    Channels channels;
    Pitch pitch;
    Time time;
    std::vector<Effect> effects;
    Loop loop;
    Envelope envelope;
    Level level;
    std::optional<MetadataOut> metadataOut;
    /** Member-wise equality. Identity is the hash (recipeHash); prefer it. */
    bool operator== (const Recipe&) const = default;
};

/** Slices per recipe, at most (tg.slicefit/1), and the method a 1.1 recipe pins in engine.algorithms.stretcher. */
inline constexpr std::size_t maxSlicePoints = 4096;
inline constexpr std::string_view slicesMethod = "tg.slicefit/1";
/** The second version (SLICEFIT2-SPEC.md): softer ends before a gap. With tail gap only: its repeated tail is research and is no recipe value (Review 11). */
inline constexpr std::string_view slicesMethod2 = "tg.slicefit/2";
/** Whether the recipe holds anything that schema 1.0 does not have. */
bool usesSchema11 (const Recipe& r);
/** Turns `r` into a slice recipe: schema 1.1, the algorithm and its version, the points, the tail, and the tempos (mode
    bpm_sync). The unused time members are cleared. validate() says whether the result is right. */
void setSlices (Recipe& r, std::vector<std::int64_t> points, double sourceBpm, double targetBpm, SliceTail tail = SliceTail::gap, std::string_view method = slicesMethod);
/** Back to a recipe without a time change, of schema 1.0: the bytes it had before setSlices when it had no time change. */
void clearSlices (Recipe& r);
/** The points for a region from its markers (source frames, ascending): the region start, then every marker strictly inside. */
std::vector<std::int64_t> slicePointsOf (const Region& region, const std::vector<std::int64_t>& markers);

/** What a neutral recipe needs to know about its source. */
struct SourceDescription
{
    std::string sampleUuid;
    std::string audioHash;          // "xxh3-128:<32 hex>"
    std::int64_t sampleRate = 0, channels = 0, frames = 0;
};

/** The renderer version a new recipe is authored with (sv_render's rendererVersion: the definition, not the last bits; ADR-0045). */
inline constexpr std::string_view defaultRenderVersion = "0.3.0";
/** The repitch resampler renderer 0.2.0 implements (r8brain-free-src 7.7, 24-bit profile). */
inline constexpr std::string_view defaultResampler = "r8brain.24/7.7";

/** A complete recipe that reproduces the source unchanged: whole region, no reverse, no DC removal,
    channels preserved, no pitch or time change, no effects, loop off, zero-length fades, no amp
    envelope, 0 dB gain, no normalisation. Every member the renderer reads is explicit. */
Recipe makeNeutral (const SourceDescription& source, std::string_view renderVersion = defaultRenderVersion);

// ---- enumeration names as in the schema -------------------------------------------------------
std::string_view toString (Curve);
std::string_view toString (ChannelMode);
std::string_view toString (RootSource);
std::string_view toString (PitchMode);
std::string_view toString (TimeMode);
std::string_view toString (TimeAlgorithm);
std::string_view toString (SliceTail);
std::string_view toString (LoopMode);
std::string_view toString (NormaliseMode);
std::string_view toString (FilterShape);
std::string_view toString (EqBandKind);
std::string_view toString (EqPhase);
std::string_view toString (Detector);
std::string_view toString (SaturationModel);
std::string_view toString (SamplerMachine);

} // namespace sv::recipe
