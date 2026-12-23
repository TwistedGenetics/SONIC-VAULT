# SV-ENG-009: "fx" in a search meant something else after SV-BETA-009

**Found by** workstream D, with a library made by the owner's build.

**Cause.** SV-BETA-009 took the word "fx" away from Vocal effect in `Vocabulary::load`. The searches use the same words, so a stored "vocal fx" meant Vocals or all Sound effects. The record of SV-BETA-013 said stored searches read as before; that was wrong.

**What it meant in 36039673.** Always Vocal effect: the word named two categories and the first was taken.

**Change.** `search::fxMeaning` (`modules/sv_search/src/Search.cpp`), for stored rules and for the search field:

| | Stored rules | Typed in Smart |
|---|---|---|
| "fx" beside a word for a voice | Vocal effect, as before | Vocal effect |
| "fx" without one | Sound effects or Vocal effect | Sound effects |

The words for a voice are the list used for file names (`library::saysVoice`), kept in one place.

**Compared with the parser of 36039673** on a copy of D's library (3,042 files), stored searches:

| Search | 36039673 | New, before the name update | New, after it |
|---|---|---|---|
| vocal fx, vox fx, vocal | 1,501 | 1,501, the same files | 789 (712 fewer, see [SV-BETA-009](SV-BETA-009.md)) |
| fx | 1,486 | 1,519 (33 more, none lost) | 1,518 (33 more, 1 lost: "Offline FX_06.wav") |
| sound fx | 1,451 | 1,484 (33 more, none lost) | 1,484 (33 more, none lost) |
| sfx | 1,484 | 1,484, the same files | 1,484, the same files |

"dark fx" and "choir fx" find nothing in this library, so they show nothing here.

**Tests.** `test_typed_query.cpp`, "SV-ENG-009"; it fails on the code of 59022a02. The meanings expected beside a voice are those of 36039673.

**Commits.** b3f70437, 4463bcd2, 982c1263.

**Not verified.** Anything on a Mac. The owner's own saved searches.
