#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace sv {

/** UUID version 7 (time-ordered), canonical lower-case text. */
std::string newUuid();
/** ISO-8601 UTC with milliseconds, e.g. 2026-11-30T14:03:00.000Z (schema convention). */
std::string nowIso();
std::int64_t nowMillis();
double monotonicSeconds();

std::string toLower (std::string_view s);
std::string trim (std::string_view s);
std::vector<std::string> split (std::string_view s, char sep);
bool startsWith (std::string_view s, std::string_view p);
bool endsWith (std::string_view s, std::string_view p);

/** UTF-8 conversions for paths (std::filesystem::path is wide on Windows). */
std::string pathToUtf8 (const std::filesystem::path& p);
std::filesystem::path utf8ToPath (std::string_view s);
/** '/'-separated path of p relative to root, or empty if p is outside root. */
std::string relativeUtf8 (const std::filesystem::path& p, const std::filesystem::path& root);

/** MIDI note naming. D-12 (interim): middle C = C3 unless the preference says C4. */
enum class NoteNaming { c3IsMiddleC, c4IsMiddleC };
std::string midiNoteName (int midi, NoteNaming naming = NoteNaming::c3IsMiddleC);

} // namespace sv
