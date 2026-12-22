#pragma once
// Type-to-search in a long menu (SV-BETA-017): which entries stay, and which one is highlighted. No JUCE, so
// the rules have unit tests; SearchCombo.h draws them.
#include <cctype>
#include <string>
#include <vector>

namespace sv::gui::menusearch {

struct Entry
{
    int id = 0;
    std::string text;
    int depth = 0;                         // 0 = top; an entry's children follow it, one deeper
    std::vector<std::string> keywords;     // other words that find it ("fx" for Sound effects)
    bool separatorBefore = false;
};
struct Shown { std::size_t index = 0; bool match = false; };          // match false: kept only to show where a match sits
struct Result { std::vector<Shown> rows; int highlighted = -1; };     // index into rows

inline std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

/** 3: the text starts with what was typed; 2: one of its words does, or a keyword; 1: it is inside; 0: no. */
inline int score (const Entry& e, const std::string& typed)
{
    const auto t = lower (e.text);
    if (t.compare (0, typed.size(), typed) == 0) return 3;
    for (const auto& k : e.keywords) if (lower (k).compare (0, typed.size(), typed) == 0) return 2;
    const auto at = t.find (typed);
    if (at == std::string::npos) return 0;
    for (auto p = at; p != std::string::npos; p = t.find (typed, p + 1))
        if (p == 0 || ! std::isalnum ((unsigned char) t[p - 1])) return 2;
    return 1;
}

/** Everything when nothing is typed (`current` highlighted). Otherwise each match, everything under it, and the
    entries above it, in the menu's own order; the best match is highlighted: of equals
    the broader one, then the first. */
inline Result filter (const std::vector<Entry>& entries, std::string typed, int current)
{
    Result r;
    while (! typed.empty() && typed.front() == ' ') typed.erase (typed.begin());
    while (! typed.empty() && typed.back() == ' ') typed.pop_back();
    typed = lower (typed);
    if (typed.empty())
    {
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            r.rows.push_back ({ i, true });
            if (entries[i].id == current) r.highlighted = (int) i;
        }
        if (r.highlighted < 0 && ! r.rows.empty()) r.highlighted = 0;
        return r;
    }
    std::vector<int> keep (entries.size(), 0), points (entries.size(), 0);   // keep: 1 above a match, 2 a match or under one
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        points[i] = score (entries[i], typed);
        if (points[i] == 0) continue;
        keep[i] = 2;
        for (std::size_t k = i + 1; k < entries.size() && entries[k].depth > entries[i].depth; ++k) keep[k] = 2;
        int depth = entries[i].depth;
        for (std::size_t k = i; k-- > 0 && depth > 0;)
            if (entries[k].depth < depth) { depth = entries[k].depth; if (keep[k] == 0) keep[k] = 1; }
    }
    int best = 0;
    std::size_t bestAt = 0;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (keep[i] == 0) continue;
        r.rows.push_back ({ i, keep[i] == 2 });
        if (points[i] > best || (points[i] == best && best > 0 && entries[i].depth < entries[bestAt].depth)) { best = points[i]; bestAt = i; r.highlighted = (int) r.rows.size() - 1; }
    }
    return r;
}

} // namespace sv::gui::menusearch
