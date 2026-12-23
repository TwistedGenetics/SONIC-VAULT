#include "sv/search/TypedQuery.h"
#include "sv/library/NameParser.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace sv::search {

namespace {
bool digits (std::string_view s) { return ! s.empty() && std::all_of (s.begin(), s.end(), [] (char c) { return std::isdigit ((unsigned char) c); }); }

/** One word as typed (between spaces), or one quoted text. */
struct Word
{
    std::string raw;
    std::vector<library::Token> tokens;
    bool quoted = false;
    bool plain = false;       // never a filter: quoted, or an identifier, or its chip was removed
    bool used = false;        // became a filter
    bool keep = false;        // became a filter and stays text too (a named break: "amen")
    std::string joined() const { std::string s; for (auto& t : tokens) { if (! s.empty()) s += ' '; s += t.lower; } return s; }
};

std::vector<Word> split (std::string_view text)
{
    std::vector<Word> out;
    std::string cur;
    auto flush = [&] (bool quoted)
    {
        Word w; w.raw = cur; w.quoted = quoted; cur.clear();
        for (auto& t : library::tokenize (w.raw)) if (t.lower != "&") w.tokens.push_back (t);
        if (! w.tokens.empty()) out.push_back (std::move (w));
    };
    bool inQuotes = false;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        char c = text[i];
        // Typographic quotes and dashes, as macOS types them.
        if ((unsigned char) c == 0xE2 && i + 2 < text.size() && (unsigned char) text[i + 1] == 0x80)
        {
            const auto b = (unsigned char) text[i + 2];
            if (b == 0x9C || b == 0x9D) { c = '"'; i += 2; }
            else if (b == 0x93 || b == 0x94) { c = '-'; i += 2; }
        }
        if (c == '"') { flush (inQuotes); inQuotes = ! inQuotes; continue; }
        if (! inQuotes && (std::isspace ((unsigned char) c) || c == '&' || c == ',' || c == ';')) { flush (false); continue; }
        cur += c;
    }
    flush (inQuotes);              // a quote not closed yet is literal to the end
    for (auto& w : out)
    {
        bool digit = false, letter = false;
        for (char c : w.raw) { if (std::isdigit ((unsigned char) c)) digit = true; else if (std::isalpha ((unsigned char) c)) letter = true; }
        // An identifier or a file name: letters and digits together, or parts joined by "_" or ".".
        w.plain = w.quoted || w.raw.find ('_') != std::string::npos || (w.tokens.size() > 1 && digit && letter)
               || (w.tokens.size() > 1 && w.raw.find ('.') != std::string::npos);
    }
    return out;
}

/** "165-175", "165-175bpm", "170bpm": a tempo written as one word. */
struct Tempo { int low = 0; std::optional<int> high; bool bpmWord = false; };
std::optional<Tempo> tempoWord (const Word& w)
{
    if (w.quoted) return std::nullopt;
    std::string s = toLower (w.raw);
    Tempo t;
    if (s.size() > 3 && s.compare (s.size() - 3, 3, "bpm") == 0) { t.bpmWord = true; s.resize (s.size() - 3); }
    const auto dash = s.find ('-');
    const auto a = s.substr (0, dash), b = dash == std::string::npos ? std::string() : s.substr (dash + 1);
    if (! digits (a) || a.size() > 3) return std::nullopt;
    t.low = std::stoi (a);
    if (dash != std::string::npos)
    {
        if (! digits (b) || b.size() > 3) return std::nullopt;
        t.high = std::stoi (b);
        if (*t.high <= t.low) return std::nullopt;
    }
    if (t.low < 40 || t.low > 300 || (t.high && *t.high > 300)) return std::nullopt;
    return t;
}

std::string phrase (const std::string& words) { return "\"" + words + "\"*"; }

/** One word as text: its parts next to each other, in order, or the word as it stands (tags and notes are
    indexed as written, names also split into parts). */
std::string wordExpression (const Word& w)
{
    const auto parts = w.joined();
    std::string asWritten;
    for (char c : w.raw)
    {
        const bool word = std::isalnum ((unsigned char) c) || c == '#' || (unsigned char) c >= 0x80;
        if (word) asWritten += (char) std::tolower ((unsigned char) c);
        else if (! asWritten.empty() && asWritten.back() != ' ') asWritten += ' ';
    }
    while (! asWritten.empty() && asWritten.back() == ' ') asWritten.pop_back();
    if (asWritten.empty() || asWritten == parts) return phrase (parts);
    return "(" + phrase (parts) + " OR " + phrase (asWritten) + ")";
}

std::string fmt (double v) { std::ostringstream o; o << v; return o.str(); }

bool sameSet (std::vector<std::int64_t> a, std::vector<std::int64_t> b) { std::sort (a.begin(), a.end()); std::sort (b.begin(), b.end()); return a == b; }
} // namespace

ParsedQuery parseTyped (const library::Vocabulary& vocab, std::string_view text, const TypedOptions& options)
{
    ParsedQuery pq;
    auto& q = pq.query;
    auto words = split (text);
    q.exactText = std::string (trim (text));
    static const char* stop[] = { "and", "with", "in", "around", "about", "approx", "the", "a", "of", "to", "bpm", "at" };
    auto isStop = [&] (const Word& w) { return ! w.plain && w.tokens.size() == 1 && std::find (std::begin (stop), std::end (stop), w.tokens[0].lower) != std::end (stop); };
    auto removed = [&] (const std::string& id) { return options.removed.count (id) != 0; };
    auto lower = [&] (std::size_t i) { return i < words.size() && ! words[i].plain && words[i].tokens.size() == 1 ? words[i].tokens[0].lower : std::string(); };
    std::vector<Chip> categories, genres, types, notes;

    if (options.mode == TypedMode::smart)
    {
        // Kinds of music, and tempo.
        std::optional<Chip> tempoChip;
        for (std::size_t i = 0; i < words.size(); ++i)
        {
            const auto w = lower (i);
            auto type = [&] (const char* label, const char* id, const std::function<void()>& set)
            {
                if (removed (id)) { words[i].plain = true; return; }
                set(); words[i].used = true; types.push_back ({ "type", label, id });
            };
            if (w == "track" || w == "tracks") { type ("Tracks", "type:track", [&] { q.contentTypes.push_back ("track"); }); continue; }
            if (w == "mixes" || w == "djmix" || w == "djmixes") { type ("DJ mixes", "type:mix", [&] { q.contentTypes.push_back ("dj_mix"); }); continue; }
            if (w == "reference") { type ("Reference music", "type:reference", [&] { q.music = Query::Music::only; }); continue; }
            const auto t = tempoWord (words[i]);
            if (! t) continue;
            double low = t->low, high = t->low;
            std::size_t last = i;
            if (t->high) high = *t->high;
            else
            {
                // "165 to 180", "165 - 180", "165 180".
                std::size_t j = i + 1;
                if (lower (j) == "to") ++j;
                std::optional<Tempo> second = j < words.size() && ! t->bpmWord ? tempoWord (words[j]) : std::nullopt;
                if (second && ! second->high && second->low > t->low) { high = second->low; last = j; }
                else
                {
                    const auto before = i > 0 ? lower (i - 1) : std::string();
                    const double spread = before == "around" || before == "about" || before == "approx" ? 10 : t->bpmWord || lower (i + 1) == "bpm" ? 2 : 5;
                    low = t->low - spread; high = t->low + spread;
                }
            }
            const std::string id = "tempo:" + fmt (low) + "-" + fmt (high);
            for (std::size_t k = i; k <= last; ++k) { if (removed (id)) words[k].plain = true; else words[k].used = true; }
            if (! removed (id)) { q.bpmMin = low; q.bpmMax = high; tempoChip = Chip { "tempo", "Tempo " + fmt (low) + "\xE2\x80\x93" + fmt (high), id }; }
            i = last;
        }
        std::vector<library::Token> all;
        for (const auto& w : words) all.insert (all.end(), w.tokens.begin(), w.tokens.end());
        const bool voice = library::saysVoice (all);
        // Words of the taxonomy, longest phrase first.
        for (std::size_t i = 0; i < words.size(); ++i)
        {
            for (int len = std::min<int> (vocab.maxWords(), (int) (words.size() - i)); len >= 1; --len)
            {
                std::string p;
                bool ok = true;
                for (int k = 0; k < len && ok; ++k)
                {
                    const auto& w = words[i + (std::size_t) k];
                    ok = ! w.plain && ! w.used;
                    if (k) p += ' ';
                    p += w.joined();
                }
                if (! ok) continue;
                const auto* terms = vocab.lookup (p);
                if (! terms && p.size() > 3 && p.back() == 's') terms = vocab.lookup (p.substr (0, p.size() - 1));
                if (! terms) continue;
                if (removed ("word:" + p)) { for (int k = 0; k < len; ++k) words[i + (std::size_t) k].plain = true; break; }
                if (p == "fx")         // SV-ENG-009
                {
                    for (auto& t : fxMeaning (vocab, voice, false))
                        if (std::find (q.categories.begin(), q.categories.end(), t.taxonId) == q.categories.end())
                        { q.categories.push_back (t.taxonId); categories.push_back ({ "category", t.name, "word:" + p }); }
                    words[i].used = true;
                    break;
                }
                bool took = false, named = false;
                for (auto& t : *terms)
                    if (t.kind == "category" && std::find (q.categories.begin(), q.categories.end(), t.taxonId) == q.categories.end())
                    { q.categories.push_back (t.taxonId); categories.push_back ({ "category", t.name, "word:" + p }); took = true; named = t.named; break; }
                for (auto& t : *terms)
                    if (t.kind == "genre" && ! took && std::find (q.genres.begin(), q.genres.end(), t.taxonId) == q.genres.end())
                    {
                        q.genres.push_back (t.taxonId);
                        std::string n = t.name;
                        if (! n.empty()) n[0] = (char) std::toupper ((unsigned char) n[0]);
                        genres.push_back ({ "genre", "Genre: " + n, "word:" + p });
                        took = true; break;
                    }
                if (took) { for (int k = 0; k < len; ++k) { words[i + (std::size_t) k].used = true; words[i + (std::size_t) k].keep = named; } break; }
            }
        }
        // A note on its own: "F#", "Gm", "F#1".
        static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };
        static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        for (auto& w : words)
        {
            if (w.used || w.plain || w.tokens.size() != 1) continue;
            const auto& o = w.tokens[0].original;
            if (o.empty() || o.size() > 3 || o[0] < 'A' || o[0] > 'G' || ! (o.size() == 1 || o[1] == '#' || o[1] == 'b' || o[1] == 'm')) continue;
            if (o.size() == 1 && words.size() == 1) continue;       // a single letter alone is just text
            int pc = pcs[o[0] - 'A'];
            if (o.size() >= 2 && o[1] == '#') pc = (pc + 1) % 12;
            if (o.size() >= 2 && o[1] == 'b') pc = (pc + 11) % 12;
            const std::string id = "note:" + o;
            if (removed (id)) { w.plain = true; continue; }
            q.pitchClass = pc;
            notes.assign (1, { "note", std::string ("Note: ") + names[pc], id });
            w.used = true;
        }
        for (auto* list : { &categories, &types }) pq.chips.insert (pq.chips.end(), list->begin(), list->end());
        if (tempoChip) pq.chips.push_back (*tempoChip);
        for (auto* list : { &notes, &genres }) pq.chips.insert (pq.chips.end(), list->begin(), list->end());
    }
    for (auto& w : words)
    {
        if (w.used && ! w.keep) continue;
        if (options.mode == TypedMode::smart && isStop (w)) continue;
        if (! q.text.empty()) { q.text += ' '; q.match += " AND "; }
        const auto plainWord = w.joined();
        q.text += w.quoted ? "\"" + w.raw + "\"" : w.tokens.size() == 1 ? plainWord : w.raw;
        q.match += wordExpression (w);
    }
    return pq;
}

bool readsTheSame (const library::Vocabulary& vocab, std::string_view text)
{
    const auto stored = parseQueryText (vocab, text).query, typed = parseTyped (vocab, text).query;
    return sameSet (stored.categories, typed.categories) && sameSet (stored.genres, typed.genres) && stored.bpmMin == typed.bpmMin && stored.bpmMax == typed.bpmMax
        && stored.pitchClass == typed.pitchClass && stored.contentTypes == typed.contentTypes && stored.music == typed.music && ftsExpression (stored.text) == typed.match;
}

SmartQuery storedForm (const library::Vocabulary& vocab, const SmartQuery& base, const ParsedQuery& typed)
{
    auto out = base;
    const auto& p = typed.query;
    auto slugOf = [&] (std::int64_t id) { for (auto& term : vocab.all()) if (term.taxonId == id) return term.slug; return std::string(); };
    auto addTo = [&] (std::vector<std::string>& list, std::int64_t id) { if (auto s = slugOf (id); ! s.empty() && std::find (list.begin(), list.end(), s) == list.end()) list.push_back (s); };
    for (auto id : p.categories) addTo (out.categories, id);
    for (auto id : p.genres) addTo (out.genres, id);
    if (! out.bpmMin && ! out.bpmMax) { out.bpmMin = p.bpmMin; out.bpmMax = p.bpmMax; }
    if (! out.pitchClass) out.pitchClass = p.pitchClass;
    if (out.music == Query::Music::automatic) out.music = p.music;
    for (auto& t : p.contentTypes) if (std::find (out.contentTypes.begin(), out.contentTypes.end(), t) == out.contentTypes.end()) out.contentTypes.push_back (t);
    out.text = p.text;
    // The words left are plain text. Read again as stored text they must give no filter and the same words.
    const auto again = parseQueryText (vocab, p.text).query;
    const bool plain = again.categories.empty() && again.genres.empty() && ! again.bpmMin && ! again.pitchClass && again.contentTypes.empty()
                    && again.music == Query::Music::automatic && ftsExpression (again.text) == p.match;
    // A named break ("amen") is a category and a word: stored as before, its text gives both again.
    const bool sameFilters = std::all_of (again.categories.begin(), again.categories.end(), [&] (auto id) { return std::find (p.categories.begin(), p.categories.end(), id) != p.categories.end(); })
                    && again.genres.empty() && ! again.bpmMin && ! again.pitchClass && again.contentTypes.empty() && again.music == Query::Music::automatic
                    && ftsExpression (again.text) == p.match;
    out.textExact = ! out.text.empty() && ! plain && ! sameFilters;
    return out;
}

} // namespace sv::search
