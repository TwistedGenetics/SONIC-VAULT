// Primary content type from the name, folders, duration, embedded sample metadata and the library's
// purpose (SV-R13). Rules are deliberately simple and listed in the engineering issue register; no
// audio model is involved. Duration supports a decision but never makes it alone.
#include "sv/library/NameParser.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cctype>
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
    const bool mixWords = hasWord (nameTokens, { "mix", "mixtape", "set", "live", "radio", "show", "tape", "podcast", "session" })
                          && (hasWord (nameTokens, { "dj", "set", "live", "radio", "show", "tape", "mixtape", "podcast" }) || trackTitle);
    const auto* p = in.parsed;
    const bool loopWord = hasWord (nameTokens, { "loop", "loops" }) || (p && p->oneShot && ! *p->oneShot);
    const bool oneShotWord = hasWord (nameTokens, { "oneshot", "hit", "shot", "stab", "chop" }) || (p && p->oneShot && *p->oneShot);
    const bool breakWord = hasWord (nameTokens, { "break", "breaks", "breakbeat", "amen", "apache", "think" })
                           || hasWord (folderTokens, { "break", "breaks", "breakbeats" });
    const bool multiWord = hasWord (nameTokens, { "multi", "multisample", "rr", "vel" }) || hasWord (folderTokens, { "multisample", "multisamples", "multi" });
    // Strong sample cues veto "track"; a tempo or note in the name counts only when the name is not a
    // title (titles contain numbers and vinyl sides such as "A1").
    const bool strongSample = in.embeddedSampleMetadata || loopWord || oneShotWord;
    const bool sampleCues = strongSample || (! trackTitle && p && (p->bpm || p->note));

    auto set = [&] (const char* type, double conf, std::string why) { r.type = type; r.confidence = conf; r.reason = std::move (why); };

    // 1. Library purpose: a reference library holds music, so durations decide only track or mix.
    if (in.libraryPurpose == "reference")
    {
        if (known && sec >= 20 * 60) set ("dj_mix", 0.9, "reference library; longer than 20 minutes");
        else set ("track", 0.9, "reference library");
        return r;
    }

    // 2. DJ mixes and long recordings.
    if (known && sec >= 20 * 60)
    {
        if (mixWords || releaseFolder || trackTitle) set ("dj_mix", 0.85, "longer than 20 minutes; mix or release naming");
        else set ("long_recording", 0.75, "longer than 20 minutes");
        return r;
    }

    // 3. Complete tracks: title naming plus a track-like duration; a release folder adds weight.
    //    Embedded sample metadata (smpl, acid, inst) is strong evidence of a sample.
    if (! strongSample && known && sec >= 90)
    {
        if (trackTitle && (releaseFolder || in.libraryPurpose == "mixed" || ! sampleCues))
        { set ("track", releaseFolder ? 0.9 : 0.8, std::string ("\"Artist - Title\" naming") + (releaseFolder ? " in a release folder" : "") + "; " + std::to_string ((int) sec) + " s"); return r; }
        if (releaseFolder && ! sampleCues)
        { set ("track", 0.7, "release folder; " + std::to_string ((int) sec) + " s; no sample naming"); return r; }
        if (in.libraryPurpose == "mixed" && ! sampleCues)
        { set ("track", 0.6, "mixed library; " + std::to_string ((int) sec) + " s; no sample naming"); return r; }
    }
    if (! strongSample && trackTitle && releaseFolder && known && sec >= 45)
    { set ("track", 0.65, "\"Artist - Title\" naming in a release folder"); return r; }

    // 4. Sample types.
    if (multiWord && p && p->note && p->note->octaveDigit) { set ("multisample", 0.7, "note with octave and multisample naming"); return r; }
    if (breakWord && (! known || sec >= 0.8)) { set ("break", 0.8, "break naming"); return r; }
    if (loopWord) { set ("loop", 0.8, "loop naming or loop metadata"); return r; }
    if (oneShotWord && (! known || sec < 10)) { set ("one_shot", 0.8, "one-shot naming"); return r; }
    if (known && sec < 3) { set ("one_shot", 0.65, "shorter than 3 s"); return r; }
    if (p && p->bpm && known && sec < 90) { set ("loop", 0.6, "tempo in the name; shorter than 90 s"); return r; }
    if (known && sec >= 180 && ! sampleCues) { set ("long_recording", 0.5, "longer than 3 minutes; no sample naming"); return r; }
    set ("unknown", 0.3, "no decisive evidence");
    return r;
}

} // namespace sv::library
