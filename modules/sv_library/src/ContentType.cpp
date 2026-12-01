// Primary content type from the name, folders, duration, embedded sample metadata and the library's
// purpose (SV-R13). Rules are deliberately simple and listed in the engineering issue register; no
// audio model is involved. Duration supports a decision but never makes it alone: a type decided
// from length with no other evidence has a confidence below 0.55 and is shown as uncertain (SV-R33).
#include "sv/library/NameParser.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>

namespace sv::library {
namespace {

bool hasWord (const std::vector<Token>& tokens, std::initializer_list<const char*> words)
{
    for (auto& t : tokens) for (auto* w : words) if (t.lower == w) return true;
    return false;
}

/** "Artist - Title", "01 Artist - Title", "A1. Artist – Title (Original Mix)" and similar. */
bool looksLikeTrackTitle (std::string_view stemIn)
{
    std::string stem (stemIn);
    std::replace (stem.begin(), stem.end(), '_', ' ');      // "Big_Vern_-_Big_Bass" is named like "Big Vern - Big Bass"
    // A spaced dash between two parts that both contain a letter; sample names use underscores.
    static const std::regex spacedDash (R"(\S.*\s(-|\xE2\x80\x93|\xE2\x80\x94)\s.*[A-Za-z])");
    static const std::regex mixSuffix (R"((\(|\[)[^)\]]*(mix|remix|edit|vip|dub|version|rework|bootleg|refix)[^)\]]*(\)|\]))", std::regex::icase);
    static const std::regex feat (R"((^|\s)(feat\.?|ft\.|featuring)\s)", std::regex::icase);
    return std::regex_search (stem, spacedDash) || std::regex_search (stem, mixSuffix) || std::regex_search (stem, feat);
}

bool folderLooksLikeRelease (const std::string& folder)
{
    static const std::regex year (R"((\(|\[)(19[5-9]\d|20[0-4]\d)(\)|\]))");
    static const std::regex releaseWord (R"((^|[\s_\-\[(])(EP|LP|Album|Single|Discography|Vinyl|Rips?|Tracks|Tunes|Music|Mixes|Mixtapes?|Tape ?packs?)($|[\s_\-\])]))", std::regex::icase);
    return std::regex_search (folder, year) || std::regex_search (folder, releaseWord) || looksLikeTrackTitle (folder);
}

} // namespace

ContentTypeResult classifyContent (const ContentTypeInput& in)
{
    ContentTypeResult r;
    const auto nameTokens = tokenize (in.stem, 0);
    std::vector<Token> folderTokens;
    bool releaseFolder = false;
    if (in.folders)
        for (std::size_t i = 0; i < in.folders->size(); ++i)
        {
            auto t = tokenize ((*in.folders)[i], (int) (in.folders->size() - i));
            folderTokens.insert (folderTokens.end(), t.begin(), t.end());
            releaseFolder = releaseFolder || folderLooksLikeRelease ((*in.folders)[i]);
        }
    const double sec = in.durationMs >= 0 ? in.durationMs / 1000.0 : -1;
    const bool known = sec >= 0;
    const bool trackTitle = looksLikeTrackTitle (in.stem);
    // Mix naming. "(Original Mix)", "(VIP Edit)" and similar in brackets name a version of a track,
    // not a DJ mix.
    std::string stemSpaced (in.stem);
    std::replace (stemSpaced.begin(), stemSpaced.end(), '_', ' ');
    static const std::regex bracketVersion (R"((\(|\[)[^)\]]*(mix|remix|edit|vip|dub|version|rework|bootleg|refix)[^)\]]*(\)|\]))", std::regex::icase);
    const bool trackVersion = std::regex_search (stemSpaced, bracketVersion);
    const bool strongMix = hasWord (nameTokens, { "dj", "mixtape", "podcast", "radio", "megamix", "live", "set", "show", "tape", "session" });
    const bool plainMix = hasWord (nameTokens, { "mix", "mixes" });
    const bool mixWords = ! trackVersion && (strongMix ? (plainMix || hasWord (nameTokens, { "dj", "mixtape", "podcast", "megamix" }) || trackTitle) : plainMix);
    // Short album pieces are music whatever their length (round 4, Q3).
    const bool albumPiece = hasWord (nameTokens, { "intro", "interlude", "outro", "skit", "reprise", "prelude", "segue" });
    // Long source material producers sample from: extended ambience, drones, field and synthesiser
    // recordings. Long, but not complete music.
    const bool sourceWords = hasWord (nameTokens, { "ambient", "ambience", "atmosphere", "atmos", "drone", "texture", "field", "recording",
                                                    "jam", "improv", "modular", "synth", "patch", "noise", "foley", "room", "tone" });
    // Round 6: acapellas and stems are source material producers sample from, not complete music,
    // even when named like a release ("Artist - Title (Acapella)"). An instrumental version is a
    // complete track and stays one.
    const bool stemWords = hasWord (nameTokens, { "acapella", "acappella", "accapella", "acapellas", "capella", "stem", "stems" })
                           || hasWord (folderTokens, { "acapella", "acapellas", "acappella", "stems" });
    const auto* p = in.parsed;
    // SV-R33: a loop category named in the filename ("beat", "top loop") is loop evidence; the
    // category and the type are decided from the same evidence, so they agree. It is a sample cue,
    // not a veto of a track title ("Soul Beat Runna" is a title).
    const bool loopCategory = p && std::any_of (p->categories.begin(), p->categories.end(), [] (const LabelHit& h)
    { return h.source == "filename" && startsWith (h.term.slug, "loop.") && h.term.slug != "loop.break"; });
    const bool drumHit = p && std::any_of (p->categories.begin(), p->categories.end(), [] (const LabelHit& h)
    { return h.source == "filename" && startsWith (h.term.slug, "drums.") && h.term.slug != "drums.fill"; });
    const bool loopWord = hasWord (nameTokens, { "loop", "loops" }) || (p && p->oneShot && ! *p->oneShot);
    const bool oneShotWord = hasWord (nameTokens, { "oneshot", "hit", "shot", "stab", "chop" }) || (p && p->oneShot && *p->oneShot);
    const bool breakWord = hasWord (nameTokens, { "break", "breaks", "breakbeat", "amen", "apache", "think" })
                           || hasWord (folderTokens, { "break", "breaks", "breakbeats" });
    const bool multiWord = hasWord (nameTokens, { "multi", "multisample", "rr", "vel" }) || hasWord (folderTokens, { "multisample", "multisamples", "multi" });
    // Strong sample cues veto "track"; a tempo or note in the name counts only when the name is not a
    // title (titles contain numbers and vinyl sides such as "A1").
    const bool strongSample = in.embeddedSampleMetadata || loopWord || oneShotWord;
    const bool sampleCues = strongSample || (! trackTitle && p && (p->bpm || p->note || loopCategory));

    auto set = [&] (const char* type, double conf, std::string why) { r.type = type; r.confidence = conf; r.reason = std::move (why); };
    auto secs = [&] { return known ? "; " + std::to_string ((int) sec) + " s" : std::string ("; length not yet known"); };

    // 1. A reference library holds music. Naming decides track or mix; duration only supports it,
    //    and a long recording not named as a mix stays "unknown" (it is still treated as music,
    //    because of the library's purpose). Round 6: the purpose is evidence, not an override.
    //    Strong sample evidence (loop or one-shot naming, sampler metadata) or a sound shorter than
    //    10 s that is not an album piece is classified by the sample rules below, as anywhere else.
    const bool shortSound = known && sec < 10 && ! albumPiece;
    if (in.libraryPurpose == "reference" && ! strongSample && ! shortSound && ! stemWords)
    {
        if (mixWords && (! known || sec >= 10 * 60)) set ("dj_mix", 0.85, "reference library; mix naming" + secs());
        else if (albumPiece) set ("track", 0.85, "reference library; intro, interlude or outro" + secs());
        else if (trackTitle) set ("track", 0.85, "reference library; \"Artist - Title\" naming" + secs());
        else if (releaseFolder && (! known || sec < 20 * 60)) set ("track", 0.75, "reference library; release folder" + secs());
        else if (known && sec >= 45 && sec < 15 * 60) set ("track", 0.6, "reference library; song length" + secs());
        else set ("unknown", 0.3, "reference library; not named as a track or mix" + secs());
        return r;
    }

    // 2. DJ mixes: mix naming, supported by a mix's length.
    if (mixWords && known && sec >= 20 * 60) { set ("dj_mix", 0.85, "mix naming; longer than 20 minutes"); return r; }

    // 3. Complete tracks: title naming in a release folder, or title naming with a track's length.
    if (! strongSample && ! sourceWords && ! stemWords)
    {
        if (trackTitle && releaseFolder && (albumPiece || ! known || sec >= 45))
        { set ("track", known && sec >= 90 ? 0.9 : 0.7, "\"Artist - Title\" naming in a release folder" + secs()); return r; }
        if (albumPiece && (trackTitle || releaseFolder)) { set ("track", 0.75, "intro, interlude or outro in a release" + secs()); return r; }
        if (trackTitle && known && sec >= 90 && (in.libraryPurpose == "mixed" || ! sampleCues))
        { set ("track", 0.8, "\"Artist - Title\" naming" + secs()); return r; }
        if (releaseFolder && ! sampleCues && known && sec >= 90)
        { set ("track", 0.7, "release folder; no sample naming" + secs()); return r; }
        if (in.libraryPurpose == "mixed" && ! sampleCues && known && sec >= 120 && sec < 20 * 60)
        { set ("track", 0.55, "mixed library; song length; no sample naming" + secs()); return r; }
    }

    // 4. Long source material: field and synthesiser recordings, extended ambience. Not music, so
    //    it keeps its labels and appears in sample searches.
    if (known && sec >= 20 * 60) { set ("long_recording", 0.6, "longer than 20 minutes; not named as a mix or release"); return r; }
    if (known && sec >= 60 && stemWords) { set ("long_recording", 0.65, "long; acapella or stem naming" + secs()); return r; }
    if (known && sec >= 60 && (sourceWords || (! sampleCues && ! trackTitle && sec >= 180)))
    { set ("long_recording", sourceWords ? 0.65 : 0.45, std::string (sourceWords ? "long; ambience, drone, field or synthesiser naming" : "long; no sample naming") + secs()); return r; }

    // 5. Sample types.
    if (multiWord && p && p->note && p->note->octaveDigit) { set ("multisample", 0.7, "note with octave and multisample naming"); return r; }
    if (breakWord && (! known || sec >= 0.8)) { set ("break", 0.8, "break naming"); return r; }
    if (loopWord) { set ("loop", 0.8, "loop naming or loop metadata"); return r; }
    if (oneShotWord && (! known || sec < 10)) { set ("one_shot", 0.8, "one-shot naming"); return r; }
    // A loop category from a synonym ("beat", "top", "construction kit") is weaker than the word "loop".
    if (loopCategory && (! known || sec >= 0.5)) { set ("loop", 0.7, "loop category in the name"); return r; }
    if (drumHit && known && sec < 3) { set ("one_shot", 0.75, "drum hit naming; shorter than 3 s"); return r; }
    // SV-R33: a tempo in the name is weighed with the length. A file that lasts a whole number of
    // beats at that tempo is a loop, however short (a bar at 174 BPM lasts 1.38 s); a longer file with
    // a tempo is a loop as before. Length alone never decides loop or one-shot with confidence: a
    // short file with no other evidence is a likely one-shot, marked as uncertain.
    if (p && p->bpm && p->bpm->confidence >= 0.6 && known && sec < 90)
    {
        const double beats = sec * p->bpm->value / 60.0;
        const double whole = std::round (beats);
        if (whole >= 1 && std::abs (beats - whole) <= 0.05)
        { set ("loop", 0.7, "tempo in the name; " + std::to_string ((int) whole) + " beats at " + std::to_string ((int) std::lround (p->bpm->value)) + " BPM"); return r; }
        if (sec >= 3) { set ("loop", 0.6, "tempo in the name; shorter than 90 s"); return r; }
    }
    if (known && sec < 3) { set ("one_shot", 0.5, "shorter than 3 s; no loop or one-shot naming, and not a whole number of beats at a tempo in the name"); return r; }
    set ("unknown", 0.3, "not enough evidence" + secs());
    return r;
}

} // namespace sv::library
