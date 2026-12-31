#pragma once
// What a list says when an edited sample cannot be rendered here (D-73; Review 12, ruling 7). It stays silent: the original is never played in the
// place of the edit. The original is named, and said to be there only when the catalogue says so.
#include <string>

namespace sv::editor {

/** `edit`: the sample's name. `why`: the renderer's or the recipe reader's reason. `original`: the source's file name, empty when it is not known.
    `available`: the library lists the file, it is not missing, and its library is online. */
inline std::string notPlayed (const std::string& edit, const std::string& why, const std::string& original, bool available)
{
    std::string t = "Cannot play \xE2\x80\x9C" + edit + "\xE2\x80\x9D: the processed edit is not available. ";
    if (! original.empty()) t += "Its original, " + original + (available ? ", is a separate sample in your library. " : ", is not available either. ");
    return t + "Reason: " + why;          // last: the status line may be cut at its end, and its tooltip has it whole
}

} // namespace sv::editor
