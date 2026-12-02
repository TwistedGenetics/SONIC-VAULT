#pragma once
// SV-R30: the Info tab's pitch warning, as a pure function so it can be tested without the interface.
// It keeps three things apart: automatic single-sound pitch detection (Phase 1, gives a root note),
// automatic musical key detection (Phase 4, not in this build), and values you supplied or cleared,
// which are never reported as missing.
#include <optional>
#include <string>

namespace sv::gui {

struct PitchFacts
{
    bool music = false;            // a complete track or mix, as searches treat it
    bool hasRoot = false;          // a root note is shown (automatic or yours)
    bool rootCleared = false;      // "none, set by you"
    bool hasKey = false;
    bool keyCleared = false;
    bool keyManual = false;        // the key shown is yours
    std::string key;               // the key shown, if any
    std::string why;               // why automatic pitch detection gave no root note
};

inline std::optional<std::string> pitchWarningText (const PitchFacts& f)
{
    const bool root = f.hasRoot || f.rootCleared;
    const bool key = f.hasKey || f.keyCleared;
    if (f.music)
    {
        if (key) return std::nullopt;   // complete music has no single root note; the key stands
        return std::string ("No key: complete music, so single-sound pitch detection does not apply, and automatic key detection for music "
                            "arrives in Phase 4. You can type the key in Key.");
    }
    if (root) return std::nullopt;
    std::string s = "No root note: " + f.why + " (automatic single-sound pitch detection).";
    if (f.hasKey) s += " Key " + f.key + (f.keyManual ? ", set by you." : ".");
    return s;
}

} // namespace sv::gui
