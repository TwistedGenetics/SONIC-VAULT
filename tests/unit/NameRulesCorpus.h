#pragma once
// SV-BETA-009: the names and folders on which the name rules before (name-parser/1.4) and after (1.5) are compared.
// The outcomes of the old rules are committed (tests/unit/fixtures/name-rules/name-parser-1.4.txt), written by
// tools/name-rules/dump_name_rules.cpp linked with NameParser.cpp of commit 69787c12.
#include "sv/library/NameParser.h"
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace namerules {

struct Name { std::vector<std::string> folders; std::string stem; };

/** `words`: every name and synonym of the taxonomy, and the words of its slugs. */
inline std::vector<Name> corpus (const std::set<std::string>& words)
{
    std::vector<Name> v;
    const std::vector<std::string> acid { "ACID_LAB_VOL_2_SAMPLE_PACK", "09 FX" }, bass { "ACID_LAB_VOL_2_SAMPLE_PACK", "03 BASS" };
    // The owner's examples, and names of the kinds his packs hold.
    for (auto* n : { "Amun Re FX_01", "Ancient Tribes FX_01", "Creation Dub FX_01", "FX_01", "Dark FX 02", "FX Loop 174", "Siren FX", "Laser_FX_C", "Vocal FX 01", "Vox_FX_03", "Dub Chant FX" })
        for (const auto& f : { std::vector<std::string> {}, acid, bass, std::vector<std::string> { "Vocals" }, std::vector<std::string> { "Vocals", "FX" }, std::vector<std::string> { "Ragga Jungle Pack", "FX" } })
            v.push_back ({ f, n });
    for (auto* n : { "808_Bass_01_F", "808_Bass_02_G#", "26.E", "Test123", "TR909_Kick_01", "Juno106_Pad_Am" }) { v.push_back ({ bass, n }); v.push_back ({ {}, n }); }
    // Names from the existing name-parser tests.
    for (auto* n : { "Dark_Jungle_Reese_Bass_F#_174", "Amen_Break_172", "Kick_01", "Vinyl_Crackle_01", "The Tip Off", "Vocal_Shout_01", "Vocal Loop 02", "Acapella_Vocal_Hook_174_Am",
                     "BassC1", "Donk_G_172", "Eb_minor_Pad", "Hoover_Stab_Rave_F_172", "Think_Break_168", "Snare Hit 03", "Rolling DnB Bass 174 bpm", "Ragga MC Hype" })
        for (const auto& f : { std::vector<std::string> {}, std::vector<std::string> { "FX" }, std::vector<std::string> { "Vinyl" }, std::vector<std::string> { "Jungle Pack", "Drum Loops" } })
            v.push_back ({ f, n });
    // Every word of the taxonomy alone, with FX beside it, and as a folder.
    for (const auto& w : words)
    {
        v.push_back ({ {}, w });
        v.push_back ({ {}, w + "_01" });
        v.push_back ({ {}, w + " FX_01" });
        v.push_back ({ {}, "FX " + w });
        v.push_back ({ acid, w + "_01" });
        v.push_back ({ { w }, "Sound_01" });
        v.push_back ({ { w }, "FX_01" });
        v.push_back ({ { w, "FX" }, "Sound_01" });
        v.push_back ({ { "FX", w }, "Sound_01" });
    }
    return v;
}

inline std::set<std::string> words (const sv::library::Vocabulary& vocab, const std::vector<std::string>& synonyms)
{
    std::set<std::string> w (synonyms.begin(), synonyms.end());
    for (const auto& t : vocab.all()) { w.insert (t.name); w.insert (t.slug.substr (t.slug.rfind ('.') + 1)); }
    return w;
}

inline std::string key (const Name& n) { std::string s; for (auto& f : n.folders) s += f + "/"; return s + n.stem; }

/** Everything the rules decide about one name, on one line. */
inline std::string outcome (const sv::library::Vocabulary& vocab, const Name& n)
{
    const auto p = sv::library::parseName (vocab, n.stem, n.folders);
    auto labels = [] (const std::vector<sv::library::LabelHit>& list)
    {
        std::vector<std::string> out;
        for (auto& h : list) { char c[16]; std::snprintf (c, sizeof c, "%.3f", h.confidence); out.push_back (h.term.slug + ":" + c + ":" + h.source); }
        std::sort (out.begin(), out.end());
        std::string s; for (auto& o : out) s += (s.empty() ? "" : ",") + o;
        return s;
    };
    const auto* best = p.primaryCategory();
    std::string s = "primary=" + (best ? best->term.slug : std::string ("-")) + " categories=" + labels (p.categories) + " genres=" + labels (p.genres) + " characteristics=" + labels (p.characteristics);
    char b[160];
    std::snprintf (b, sizeof b, " bpm=%.1f note=%d/%d/%d shot=%d variation=%d", p.bpm ? p.bpm->value : -1.0, p.note ? p.note->pitchClass : -1, p.note && p.note->octaveDigit ? *p.note->octaveDigit : -99,
                   p.note ? (int) p.note->mode : -1, p.oneShot ? (int) *p.oneShot : -1, p.variation.value_or (-1));
    return s + b;
}

} // namespace namerules
