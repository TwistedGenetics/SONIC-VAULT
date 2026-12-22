#include "sv/library/NameParser.h"
#include "sv/db/Database.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace sv::library {

void Vocabulary::add (const std::string& phraseIn0, const Term& t0)
{
    // A leading '=' marks a named-instance synonym (taxonomy.json: "=amen").
    Term t = t0;
    std::string phraseIn = phraseIn0;
    if (! phraseIn.empty() && phraseIn[0] == '=') { t.named = true; phraseIn = phraseIn.substr (1); }
    // Normalise: lower case, separators to single spaces.
    std::string phrase;
    for (char c : toLower (phraseIn))
    {
        const bool word = std::isalnum ((unsigned char) c) || c == '#' || c == '&';
        if (word) phrase += c;
        else if (! phrase.empty() && phrase.back() != ' ') phrase += ' ';
    }
    while (! phrase.empty() && phrase.back() == ' ') phrase.pop_back();
    if (phrase.empty()) return;
    auto& v = map[phrase];
    for (auto& e : v) if (e.taxonId == t.taxonId && e.kind == t.kind && e.slug == t.slug) return;
    v.push_back (t);
    maxWords_ = std::max (maxWords_, (int) std::count (phrase.begin(), phrase.end(), ' ') + 1);
}

Vocabulary Vocabulary::load (db::Database& db)
{
    Vocabulary v;
    auto st = db.prepare ("SELECT id, kind, slug, name, synonyms FROM taxonomy ORDER BY id");
    while (st.step())
    {
        Term t { st.int64 (0), st.text (1), st.text (2), st.text (3), 0 };
        t.depth = (int) std::count (t.slug.begin(), t.slug.end(), '.');
        v.terms.push_back (t);
        v.add (t.name, t);
        const auto last = t.slug.substr (t.slug.rfind ('.') == std::string::npos ? 0 : t.slug.rfind ('.') + 1);
        // A bare slug word names the node only near the top ("kick", "reese"); deeper nodes are
        // variants ("jungle" in drums.kick.jungle) and need their full name or a synonym.
        // SV-R33: the loop sub-categories' slug words name an instrument ("bass", "drum", "vocal",
        // "percussion", "melodic"), not a loop. "Bass" alone is a bass, never a "Bass loop"; these
        // nodes match only by their name ("bass loop") or a listed synonym.
        const bool loopChild = t.depth == 1 && startsWith (t.slug, "loop.");
        // SV-BETA-009: "fx" alone is a sound effect, not a "Vocal effect" (parseName adds that when the name
        // or folder also speaks of a voice).
        const bool vocalEffect = t.slug == "vocals.fx";
        if (t.kind == "category" && t.depth <= 1 && ! loopChild && ! vocalEffect && last.find ('_') == std::string::npos && ! std::isdigit ((unsigned char) last[0])) v.add (last, t);
        if (! st.isNull (4))
            if (auto syn = json::parse (st.text (4)))
                for (auto& s : syn->items()) v.add (s.asString(), t);
    }
    // Common spellings the taxonomy file does not list (genres are a flat list of names).
    const std::pair<const char*, const char*> extra[] = {
        { "dnb", "drum-bass" }, { "d&b", "drum-bass" }, { "d n b", "drum-bass" }, { "drum and bass", "drum-bass" },
        { "drum n bass", "drum-bass" }, { "drumnbass", "drum-bass" }, { "neurofunk", "drum-bass" },
        { "ukg", "uk-garage" }, { "2step", "uk-garage" }, { "2 step", "uk-garage" }, { "garage", "uk-garage" },
        { "speedgarage", "speed-garage" }, { "junglist", "jungle" }, { "ragga jungle", "jungle" },
        { "hardcore", "hardcore" } };
    for (auto& [phrase, slug] : extra)
        if (auto t = v.bySlug ("genre", slug)) v.add (phrase, *t);
    // SV-R33: "drum" on its own named the drum loop (the loop node's slug word); it names drums.
    if (auto t = v.bySlug ("category", "drums")) v.add ("drum", *t);
    return v;
}

Vocabulary Vocabulary::fromTerms (const std::vector<std::pair<std::string, Term>>& list)
{
    Vocabulary v;
    for (auto& [p, t] : list) { v.terms.push_back (t); v.add (p, t); }
    return v;
}

const std::vector<Term>* Vocabulary::lookup (std::string_view phrase) const
{
    auto it = map.find (std::string (phrase));
    return it == map.end() ? nullptr : &it->second;
}

std::optional<Term> Vocabulary::bySlug (std::string_view kind, std::string_view slug) const
{
    for (auto& t : terms) if (t.kind == kind && t.slug == slug) return t;
    return std::nullopt;
}

std::vector<std::int64_t> Vocabulary::subtree (std::int64_t id) const
{
    std::vector<std::int64_t> out;
    const Term* root = nullptr;
    for (auto& t : terms) if (t.taxonId == id) root = &t;
    if (! root) return { id };
    for (auto& t : terms)
        if (t.kind == root->kind && (t.slug == root->slug || startsWith (t.slug, root->slug + ".")))
            out.push_back (t.taxonId);
    return out;
}

// ---- tokenizer -------------------------------------------------------------------------------
static bool isNoteToken (std::string_view s)
{
    // [A-G] (#|b|sharp|flat)? (m|min|minor|maj|major)? (-?[0-9])?
    if (s.empty() || s[0] < 'A' || s[0] > 'G') return false;
    std::size_t i = 1;
    auto eat = [&] (std::string_view w) { if (s.substr (i, w.size()) == w) { i += w.size(); return true; } return false; };
    if (! eat ("#")) if (! eat ("sharp")) if (! eat ("flat")) eat ("b");
    if (! eat ("minor")) if (! eat ("major")) if (! eat ("min")) if (! eat ("maj")) eat ("m");
    if (i < s.size() && s[i] == '-') ++i;
    if (i < s.size() && std::isdigit ((unsigned char) s[i])) ++i;
    return i == s.size();
}

std::vector<Token> tokenize (std::string_view text, int group)
{
    std::vector<Token> out;
    std::string piece;
    auto flushPiece = [&]
    {
        if (piece.empty()) return;
        static const char* whole[] = { "dnb", "ukg", "dj", "mc", "sfx", "vox", "lofi", "hihat", "hihats", "fx" };
        const std::string lowerPiece = toLower (piece);
        if ((isNoteToken (piece) && piece.size() <= 7) || std::find (std::begin (whole), std::end (whole), lowerPiece) != std::end (whole))
        { out.push_back ({ lowerPiece, piece, group }); piece.clear(); return; }
        std::string cur;
        const std::size_t firstPart = out.size();
        auto push = [&]
        {
            if (cur.empty()) return;
            // Re-join a note letter and its octave digit split apart by camelCase ("BassC1", "BassF#1").
            if (out.size() > firstPart && cur.size() == 1 && std::isdigit ((unsigned char) cur[0]))
            {
                const std::string& prev = out.back().original;
                if ((prev.size() == 1 || (prev.size() == 2 && (prev[1] == '#' || prev[1] == 'b'))) && prev[0] >= 'A' && prev[0] <= 'G')
                { out.back().original += cur; out.back().lower = toLower (out.back().original); cur.clear(); return; }
            }
            out.push_back ({ toLower (cur), cur, group }); cur.clear();
        };
        for (std::size_t i = 0; i < piece.size(); ++i)
        {
            const char c = piece[i];
            if (! cur.empty())
            {
                const char p = cur.back();
                const bool digitChange = std::isdigit ((unsigned char) c) != std::isdigit ((unsigned char) p);
                const bool camel = std::isupper ((unsigned char) c) && std::islower ((unsigned char) p);
                const bool acronymEnd = std::isupper ((unsigned char) c) && std::isupper ((unsigned char) p)
                                        && i + 1 < piece.size() && std::islower ((unsigned char) piece[i + 1]);
                if (digitChange || camel || acronymEnd) push();
            }
            cur += c;
        }
        push();
        piece.clear();
    };
    for (char c : text)
    {
        const bool keep = std::isalnum ((unsigned char) c) || c == '#' || (unsigned char) c >= 0x80;
        if (keep) piece += c;
        else if (c == '&' ) { flushPiece(); out.push_back ({ "&", "&", group }); }
        else flushPiece();
    }
    flushPiece();
    return out;
}

// ---- parser -------------------------------------------------------------------------------------
int midiFromNote (int pc, int octave, bool c4IsMiddleC) { return (octave + (c4IsMiddleC ? 1 : 2)) * 12 + pc; }

int nearestWithPitchClass (int pc, double detected)
{
    const int base = (int) std::floor (detected / 12.0) * 12 + pc;
    int best = base; double d = 1e9;
    for (int cand : { base - 12, base, base + 12 })
        if (std::abs (cand - detected) < d) { d = std::abs (cand - detected); best = cand; }
    return std::clamp (best, 0, 127);
}

static std::optional<NoteHit> parseNote (const Token& t)
{
    const std::string& s = t.original;
    if (! isNoteToken (s)) return std::nullopt;
    static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };   // A..G
    NoteHit n;
    n.pitchClass = pcs[s[0] - 'A'];
    std::size_t i = 1;
    auto eat = [&] (std::string_view w) { if (std::string_view (s).substr (i, w.size()) == w) { i += w.size(); return true; } return false; };
    if (eat ("#") || eat ("sharp")) n.pitchClass = (n.pitchClass + 1) % 12;
    else if (eat ("flat") || eat ("b")) n.pitchClass = (n.pitchClass + 11) % 12;
    if (eat ("minor") || eat ("min")) n.mode = NoteHit::Mode::minor;
    else if (eat ("major") || eat ("maj")) n.mode = NoteHit::Mode::major;
    else if (eat ("m")) n.mode = NoteHit::Mode::minor;
    bool neg = false;
    if (i < s.size() && s[i] == '-') { neg = true; ++i; }
    if (i < s.size()) n.octaveDigit = (s[i] - '0') * (neg ? -1 : 1);
    // A lone capital letter is weak evidence ("G" in "Donk_G_172"); explicit forms are strong.
    const bool lone = s.size() == 1;
    n.confidence = lone ? 0.55 : (n.octaveDigit ? 0.8 : 0.7);
    n.matched = s;
    return n;
}

/** A note token with a minor or major mark: "Fm", "Ebm", "F#min", "Cmaj" (not "FM" or "fm"). */
static bool isKeyToken (const std::string& s)
{
    if (! isNoteToken (s)) return false;
    Token t { toLower (s), s, 0 };
    const auto n = parseNote (t);
    return n && n->mode != NoteHit::Mode::none;
}

static std::string singular (const std::string& w)
{
    if (w.size() > 3 && w.back() == 's' && w[w.size() - 2] != 's') return w.substr (0, w.size() - 1);
    return w;
}

ParsedName parseName (const Vocabulary& vocab, std::string_view stem, const std::vector<std::string>& folders)
{
    ParsedName out;
    std::vector<Token> tokens = tokenize (stem, 0);
    for (std::size_t f = 0; f < folders.size(); ++f)
    {
        auto ft = tokenize (folders[f], (int) (folders.size() - f));   // nearest folder = 1
        tokens.insert (tokens.end(), ft.begin(), ft.end());
    }

    auto sourceOf = [] (int group) { return group == 0 ? std::string ("filename") : std::string ("folder"); };
    auto groupWeight = [] (int group) { return group == 0 ? 1.0 : std::max (0.45, 0.75 - 0.08 * (group - 1)); };

    std::vector<bool> used (tokens.size(), false);
    // SV-R34: a note written with a minor or major mark ("Fm", "Ebm", "F#maj") is a key. "FM" and
    // "fm" are FM synthesis; "Fm" is F minor and is never matched against the vocabulary.
    for (std::size_t i = 0; i < tokens.size(); ++i)
        if (isKeyToken (tokens[i].original)) used[i] = true;
    auto addLabel = [&] (std::vector<LabelHit>& list, const Term& t, double conf, const std::string& src, const std::string& m)
    {
        for (auto& h : list) if (h.term.taxonId == t.taxonId) { if (conf > h.confidence) { h.confidence = conf; h.source = src; h.matched = m; } return; }
        list.push_back ({ t, conf, src, m });
    };

    double effectWeight = 0;      // of the strongest bare "FX" (SV-BETA-009, below)
    // Longest phrase first, within one group (filename or a single folder name).
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        if (used[i]) continue;
        for (int len = vocab.maxWords(); len >= 1; --len)
        {
            if (i + (std::size_t) len > tokens.size()) continue;
            bool sameGroup = true;
            std::string phrase;
            for (int k = 0; k < len; ++k)
            {
                if (used[i + (std::size_t) k] || tokens[i + (std::size_t) k].group != tokens[i].group) { sameGroup = false; break; }
                if (k) phrase += ' ';
                phrase += tokens[i + (std::size_t) k].lower;
            }
            if (! sameGroup) continue;
            // Release words in folder names ("Jungle Fever EP", "Classics LP", "Vinyl rips") are not
            // instruments or loops (SV-R13): these single words count only in the filename itself.
            if (len == 1 && tokens[i].group != 0 && (phrase == "ep" || phrase == "lp" || phrase == "vinyl")) continue;
            const auto* terms = vocab.lookup (phrase);
            // Plurals, including the last word of a phrase ("drum loops" is "drum loop", not "drums" and "loops").
            if (! terms) terms = vocab.lookup (singular (phrase));
            if (! terms) continue;
            const double w = groupWeight (tokens[i].group);
            const std::string src = sourceOf (tokens[i].group);
            for (auto& t : *terms)
            {
                // Specific matches (deeper nodes, multi-word phrases) are better evidence.
                const double base = 0.6 + 0.05 * std::min (2, t.depth) + (len > 1 ? 0.05 : 0.0);
                if (t.kind == "category") addLabel (out.categories, t, base * w, src, phrase);
                else if (t.kind == "genre") addLabel (out.genres, t, 0.7 * w, src, phrase);
                else addLabel (out.characteristics, t, 0.6 * w, src, phrase);
                if (t.slug == "fx" && phrase == "fx") effectWeight = std::max (effectWeight, w);
            }
            for (int k = 0; k < len; ++k) used[i + (std::size_t) k] = true;
            break;
        }
    }

    // SV-BETA-009: an "FX" is a Vocal effect only with vocal evidence: a word for a voice in the file name or a
    // folder ("Vocal FX", "Vocals/FX"). "ragga", "hype", "mc", "chop" and "phrase" name styles and edits too, so
    // they are not that evidence. The effect keeps the strength of the FX word, one level more specific.
    {
        auto voice = [] (const LabelHit& h)
        {
            if (h.term.slug == "vocals") return true;
            // "vocal loop", "vox chop": the word for a voice is inside the longer phrase that was matched.
            for (std::size_t at = 0; at < h.matched.size();)
            {
                const auto end = std::min (h.matched.find (' ', at), h.matched.size());
                const auto word = std::string_view (h.matched).substr (at, end - at);
                if (word == "vocal" || word == "vocals" || word == "vox" || word == "voice") return true;
                at = end + 1;
            }
            if (! startsWith (h.term.slug, "vocals.") || h.term.slug == "vocals.chop" || h.term.slug == "vocals.phrase") return false;
            return h.matched != "ragga" && h.matched != "mc" && h.matched != "hype";
        };
        const auto fx = std::find_if (out.categories.begin(), out.categories.end(), [] (const LabelHit& h) { return h.term.slug == "fx" && h.matched == "fx"; });
        if (fx != out.categories.end() && std::any_of (out.categories.begin(), out.categories.end(), voice))
            if (auto effect = vocab.bySlug ("category", "vocals.fx"))
            {
                // Beside the FX it came from: of labels equally strong, the first is the primary one.
                const LabelHit base = *fx;
                if (std::none_of (out.categories.begin(), out.categories.end(), [&] (const LabelHit& h) { return h.term.taxonId == effect->taxonId; }))
                    out.categories.insert (fx, { *effect, 0, base.source, base.matched });
                addLabel (out.categories, *effect, (0.6 + 0.05 * std::min (2, effect->depth)) * effectWeight, base.source, base.matched);
            }
    }

    // Tempo, notes, loop/one-shot, variation (filename first, then nearest folders).
    const bool drumOneShot = std::any_of (out.categories.begin(), out.categories.end(), [] (const LabelHit& h)
    { return startsWith (h.term.slug, "drums.") && h.source == "filename"; });
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        const Token& t = tokens[i];
        const double w = groupWeight (t.group);
        const std::string src = sourceOf (t.group);
        const bool isNum = ! t.lower.empty() && std::all_of (t.lower.begin(), t.lower.end(), [] (char c) { return std::isdigit ((unsigned char) c); });
        if (isNum && t.lower.size() <= 3)
        {
            const int n = std::stoi (t.lower);
            const bool bpmWordNext = i + 1 < tokens.size() && tokens[i + 1].group == t.group && tokens[i + 1].lower == "bpm";
            const bool bpmWordPrev = i > 0 && tokens[i - 1].group == t.group && tokens[i - 1].lower == "bpm";
            double conf = 0;
            if ((bpmWordNext || bpmWordPrev) && n >= 40 && n <= 300) conf = 0.95;
            else if (n >= 70 && n <= 200 && n != 808 && n != 909 && n != 303 && t.lower.size() >= 2 && t.lower[0] != '0')
                conf = drumOneShot ? 0.35 : 0.7;
            if (conf > 0)
            {
                conf *= w;
                if (! out.bpm || conf > out.bpm->confidence) out.bpm = NumberHit { (double) n, conf, src };
                continue;
            }
            if (t.group == 0 && n < 100 && (t.lower[0] == '0' || i + 1 == tokens.size() || tokens[i + 1].group != 0))
                if (! out.variation) out.variation = n;
            continue;
        }
        if (auto note = parseNote (t))
        {
            // SV-R34: a mode written as its own word ("Eb_minor", "F# Major") belongs to the note.
            if (note->mode == NoteHit::Mode::none && i + 1 < tokens.size() && tokens[i + 1].group == t.group)
            {
                const std::string& m = tokens[i + 1].lower;
                if (m == "minor" || m == "min") note->mode = NoteHit::Mode::minor;
                else if (m == "major" || m == "maj") note->mode = NoteHit::Mode::major;
                if (note->mode != NoteHit::Mode::none) { note->matched += " " + tokens[i + 1].original; if (note->confidence < 0.7) note->confidence = 0.7; }
            }
            note->confidence *= w;
            note->source = src;
            if (! out.note || note->confidence > out.note->confidence) out.note = note;
            continue;
        }
        if (t.lower == "loop" || t.lower == "loops" || (t.lower == "lp" && t.group == 0))
        { const double c = 0.75 * w; if (c > out.oneShotConfidence) { out.oneShot = false; out.oneShotConfidence = c; } }
        else if (t.lower == "oneshot" || t.lower == "shot" || t.lower == "hit" || t.lower == "oneshots")
        { const double c = 0.7 * w; if (c > out.oneShotConfidence) { out.oneShot = true; out.oneShotConfidence = c; } }
    }
    return out;
}

const LabelHit* ParsedName::primaryCategory() const
{
    const LabelHit* best = nullptr;
    for (auto& h : categories)
        if (! best || h.confidence > best->confidence + 1e-9
            || (std::abs (h.confidence - best->confidence) <= 1e-9 && h.term.depth > best->term.depth))
            best = &h;
    return best;
}

} // namespace sv::library
