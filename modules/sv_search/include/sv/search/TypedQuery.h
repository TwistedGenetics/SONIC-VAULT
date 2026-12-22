#pragma once
// What the person types in the search field (SV-BETA-013). Two modes:
//   Smart: words the taxonomy knows, a tempo, a range and a note become filters, each one a chip that can
//          be removed on its own (its words are then plain text). Only whole words do: a number or a
//          note letter inside a longer word ("Test123", "TR909", "808_Bass_01_F") is part of a name.
//   Text:  every word is plain text; nothing becomes a filter.
// Quoted text is literal in both. In both, a file whose name is what was typed is never hidden by a filter the
// text made, and is listed first (Query::exactText, Engine::withExactNames).
//
// parseQueryText (Search.h) stays the reading of stored smart folders and saved searches, unchanged, so what
// they list does not change. A text that the two read differently is stored with its rules spelled out and
// "textMode":"exact" (SmartQuery::textExact, stored version 3).
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include <set>

namespace sv::search {

enum class TypedMode { smart, text };

struct TypedOptions
{
    TypedMode mode = TypedMode::smart;
    std::set<std::string> removed;      // Chip::id of the chips the person removed
};

/** Chips carry an id here (the filter and the words it came from). Query::text keeps the words that are not
    filters, as typed; Query::match is their full-text expression. */
ParsedQuery parseTyped (const library::Vocabulary& vocab, std::string_view text, const TypedOptions& options = {});

/** True when a stored text means the same typed in the search field as it does stored. */
bool readsTheSame (const library::Vocabulary& vocab, std::string_view text);

/** The rules of what was typed: its filters as rules and its words. Stored as before when the stored reading of
    the text is the same; otherwise with textExact. `base` gives the other rules (library, rating, ...); a rule
    of base wins over one the text implies. */
SmartQuery storedForm (const library::Vocabulary& vocab, const SmartQuery& base, const ParsedQuery& typed);

} // namespace sv::search
