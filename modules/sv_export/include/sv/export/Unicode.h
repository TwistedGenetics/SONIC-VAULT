#pragma once
// Unicode helpers for file names (architecture §5.4): UTF-8 decoding and encoding, canonical normalisation
// (NFC, NFD), full case folding and ASCII transliteration. Tables are generated from the Unicode Character
// Database by modules/sv_export/tools/gen_unicode_tables.py.
#include <cstddef>
#include <string>
#include <string_view>

namespace sv::exp::unicode {

/** Version of the Unicode Character Database the tables were generated from. */
const char* dataVersion();

/** Decodes UTF-8. Invalid sequences (overlong, surrogates, out of range, truncated) become U+FFFD;
 *  `valid` (if given) is set to false when that happened. */
std::u32string decode (std::string_view utf8, bool* valid = nullptr);
std::string encode (std::u32string_view text);

std::u32string nfd (std::u32string_view);
std::u32string nfc (std::u32string_view);
std::string nfd (std::string_view utf8);
std::string nfc (std::string_view utf8);

/** Full case folding (Unicode CaseFolding.txt statuses C and F), as Python's str.casefold. */
std::u32string caseFold (std::u32string_view);

/** Canonical combining class (0 for starters). */
int combiningClass (char32_t);

/** ASCII transliteration: canonical decomposition, combining marks dropped, a few letters spelled out
 *  (ß→ss, æ→ae, ø→o, œ→oe, ł→l, đ→d, þ→th, ...); any other non-ASCII character becomes `replacement`. */
std::string toAscii (std::string_view utf8, char replacement = '_');

/** Lengths in the units file systems count. */
std::size_t utf16Units (std::u32string_view);
std::size_t utf8Bytes (std::u32string_view);

} // namespace sv::exp::unicode
