#pragma once
// Filename and folder parser (§5): categories, genres, characteristics, tempo, note/key, loop or
// one-shot and variation number, each with a confidence. Vocabulary comes from the taxonomy table
// (names and synonyms) plus a few genre spellings; nothing here reads audio.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

inline constexpr const char* nameParserVersion = "name-parser/1.5";   // 1.5 (SV-BETA-009): "FX" alone is a sound effect; 1.3 (SV-R33, SV-R34): loop words, keys, pitch class; 1.4 (SV-R41): explicit octave evidence always recorded
// Stage versions recorded per file (SV-R22). The parser handles file and folder names in one pass;
// each has its own version so a change to one is visible on its own.
inline constexpr const char* filenameRulesVersion = "filename/1.5";   // 1.5 (SV-BETA-009); 1.4 (SV-R41): root note from explicit octave evidence first; octave conflicts
inline constexpr const char* folderRulesVersion = "folder/1.4";   // 1.4 (SV-BETA-009)
inline constexpr const char* contentTypeVersion = "content-type/2.2";   // 2.1 (round 6): sample evidence in reference libraries; 2.2 (SV-R33): loop categories, tempo before length

struct Term
{
    std::int64_t taxonId = 0;
    std::string kind;      // category | genre | characteristic
    std::string slug;      // 'bass.reese'
    std::string name;
    int depth = 0;         // number of dots in slug
    /** Matched through a named-instance synonym ("amen", "think": a particular break). It classifies
        like any synonym, but in a search it also requires the word itself (SV-R21). */
    bool named = false;
};

class Vocabulary
{
public:
    static Vocabulary load (db::Database& db);
    static Vocabulary fromTerms (const std::vector<std::pair<std::string, Term>>& phraseToTerm);   // tests
    const std::vector<Term>* lookup (std::string_view phrase) const;
    int maxWords() const { return maxWords_; }
    std::optional<Term> bySlug (std::string_view kind, std::string_view slug) const;
    const std::vector<Term>& all() const { return terms; }
    /** Ids of a category and all its descendants (for search filters). */
    std::vector<std::int64_t> subtree (std::int64_t taxonId) const;
private:
    void add (const std::string& phrase, const Term& t);
    std::unordered_map<std::string, std::vector<Term>> map;
    std::vector<Term> terms;
    int maxWords_ = 1;
};

struct Token
{
    std::string lower;          // lower-case text
    std::string original;       // as written (case kept, for note letters)
    int group = 0;              // 0 = filename, 1.. = folder depth counted from the file upwards
};
/** Splits on separators, camelCase and letter/digit boundaries, but keeps note tokens (F#1, Gm, Ebm). */
std::vector<Token> tokenize (std::string_view text, int group = 0);
/** Whether a word is one for a voice ("vocal", "vox", "choir", "chant" and others). Beside one, "FX" is a Vocal effect, in names
    (SV-BETA-009) and in searches (SV-ENG-009): this is the one list for both. "mc", "ragga", "hype", "chop" and "phrase" are not in it. */
bool saysVoice (const std::vector<Token>& tokens);

struct LabelHit { Term term; double confidence = 0; std::string source; std::string matched; };
struct NumberHit { double value = 0; double confidence = 0; std::string source; };
struct NoteHit
{
    int pitchClass = 0;                 // 0 = C
    std::optional<int> octaveDigit;     // as written ('1' in F#1); interpretation is the caller's (D-12)
    enum class Mode { none, major, minor } mode = Mode::none;
    double confidence = 0;
    std::string source;
    std::string matched;
};

struct ParsedName
{
    std::vector<LabelHit> categories, genres, characteristics;
    std::optional<NumberHit> bpm;
    std::optional<NoteHit> note;
    std::optional<bool> oneShot;        // true = one-shot, false = loop
    double oneShotConfidence = 0;
    std::optional<int> variation;
    /** The most specific, most confident category hit, if any. */
    const LabelHit* primaryCategory() const;
};

/** folders: library-relative folder components, outermost first. */
ParsedName parseName (const Vocabulary& vocab, std::string_view filenameStem, const std::vector<std::string>& folders);

/** Note helpers. midiFromOctaveDigit uses middle C = C3 (=60) unless c4IsMiddleC. */
int midiFromNote (int pitchClass, int octaveDigit, bool c4IsMiddleC = false);
/** The MIDI note with this pitch class nearest to a (fractional) detected MIDI value. */
int nearestWithPitchClass (int pitchClass, double detectedMidi);

// ---- primary content type (SV-R13) ------------------------------------------------------------------
/** What a file is, before any instrument category: complete tracks and DJ mixes must not become
    "Bass" or "Electric piano" because of words in their titles. */
struct ContentTypeInput
{
    std::string_view stem;                          // filename without extension
    const std::vector<std::string>* folders = nullptr;   // relative folders, outermost first
    double durationMs = -1;                         // -1 = unknown
    std::string libraryPurpose = "samples";         // samples | reference | mixed
    const ParsedName* parsed = nullptr;
    bool embeddedSampleMetadata = false;            // smpl / inst / acid chunk present
};
struct ContentTypeResult
{
    std::string type = "unknown";   // one_shot, break, loop, multisample, track, dj_mix, long_recording, unknown
    double confidence = 0;
    std::string reason;             // short evidence, shown in the inspector
};
ContentTypeResult classifyContent (const ContentTypeInput& in);
/** Complete music (track, DJ mix): words in the name are titles, not sound descriptions. A long
    recording (field recording, synthesiser jam, extended ambience) is source material and keeps its
    labels (round 4, Q3). */
inline bool isMusicContent (std::string_view type) { return type == "track" || type == "dj_mix"; }

} // namespace sv::library
