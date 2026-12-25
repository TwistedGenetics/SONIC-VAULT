# ADR-0035: stored queries say when their text is plain words (version 3)

- **Status:** Proposed (accepted by the lead on 22 December 2026 for the corrective build; to be indexed by the lead)
- **Date:** 22 December 2026
- **Concerns:** SV-BETA-013; `saved_queries.query_json`; D-38 (version 2); contract C7 (backups carry the rules of smart folders)

## Context

The search field turned parts of names into filters: "Test123" became a tempo of 118 to 128 and hid the file with that name. The field now reads only whole words as filters (`search::parseTyped`). Stored smart folders and saved searches keep text too, and that text is read again each time the folder is listed. If the new reading were used for stored text, folders people already have would list something else. If the old one were used for new folders, a folder saved from "Test123" would list files at 118 to 128 BPM.

## Decision

1. Stored text of versions 1 and 2 is read by the old function, `search::parseQueryText`. One word in it changed on 23 December 2026 (SV-ENG-009): see Consequences.
2. A search saved now is stored as its filters (rules) and the words left. When the old reading of those words would differ, the definition is written as **version 3** with `"textMode":"exact"`: the text is plain words and none of it becomes a filter.
3. Version 3 is written only then. Every other definition is written byte for byte as before (version 1, or 2 for Any).
4. `textMode` is accepted only in version 3 or later and only with the value `exact`; anything else is refused, as every unknown rule is.

## Consequences

- Existing folders and saved searches list what they listed, including those whose text the old reading misunderstood, with one exception. The bare word "fx" used to mean Vocal effect only. Beside a word for a voice it still does; alone in a stored rule it now means Sound effects or Vocal effect, so such a rule can list more files and drops none because of the word. What a rule lists also follows the categories of the files, which SV-BETA-009 corrected. Editing the words of such a folder stores the new meaning.
- An older build refuses a version 3 definition with "written by a newer version" and lists nothing for it, as it did for version 2.
- A backup carries version 3 rules unchanged. The backup format (C7 1.0) does not change; an older build refuses the whole backup when it holds such a rule, because it checks every rule.
- No SQL schema change.

## Alternatives not taken

- Quoting the words in the stored text: the old function drops quotes, so older and newer builds would read the same text differently without saying so.
- Reading all stored text the new way: changes what existing folders list.
