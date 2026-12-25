#pragma once
// A root note as typed ("F1", "f#-1", "Bb2", a MIDI number), read or refused with the reason (SV-BETA-018).
// No JUCE, so the rules have unit tests.
#include <cctype>
#include <optional>
#include <string>

namespace sv::gui::noteentry {

struct Entry { std::optional<int> midi; std::string problem; };      // both empty: nothing typed (no root note)

inline Entry parse (std::string text, bool c4IsMiddleC)
{
    std::string s;
    for (char c : text) if (! std::isspace ((unsigned char) c)) s += c;
    if (s.empty()) return {};
    auto whole = [] (const std::string& v) { return ! v.empty() && v.size() <= 3 && v.find_first_not_of ("0123456789") == std::string::npos; };
    if (whole (s))
    {
        const int n = std::stoi (s);
        if (n > 127) return { std::nullopt, "MIDI note numbers go from 0 to 127." };
        return { n, {} };
    }
    static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };
    const char letter = (char) std::toupper ((unsigned char) s[0]);
    const std::string example = c4IsMiddleC ? "F2" : "F1";
    if (letter < 'A' || letter > 'G') return { std::nullopt, "Type a note with its octave, for example " + example + ", or a MIDI number." };
    int pc = pcs[letter - 'A'];
    std::size_t i = 1;
    std::string note (1, letter);
    if (i < s.size() && s[i] == '#') { pc += 1; note += '#'; ++i; }
    else if (i < s.size() && s[i] == 'b') { pc -= 1; note += 'b'; ++i; }
    const auto rest = s.substr (i);
    if (rest.empty()) return { std::nullopt, "Add the octave, for example " + note + (c4IsMiddleC ? "2" : "1") + ". " + note + " alone fits every octave." };
    const bool negative = rest[0] == '-';
    const auto number = negative ? rest.substr (1) : rest;
    if (! whole (number)) return { std::nullopt, "Type a note with its octave, for example " + example + ", or a MIDI number." };
    const int midi = ((negative ? -1 : 1) * std::stoi (number) + (c4IsMiddleC ? 1 : 2)) * 12 + pc;
    if (midi < 0 || midi > 127) return { std::nullopt, c4IsMiddleC ? "That is outside the MIDI range (C-1 to G9)." : "That is outside the MIDI range (C-2 to G8)." };
    return { midi, {} };
}

} // namespace sv::gui::noteentry
