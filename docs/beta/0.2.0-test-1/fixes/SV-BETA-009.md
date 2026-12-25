# SV-BETA-009: generic FX filed as Vocal effect

**Symptom.** "Amun Re FX_01.wav" and others in "09 FX" were categorised Vocal effect.

**Cause.** `Vocabulary::load` (`modules/sv_library/src/NameParser.cpp`) lets the last word of a category's slug name it. `vocals.fx` ends in "fx", so "FX" meant both Sound effects and Vocal effect, and the more specific one won.

**Change.** "FX" names Sound effects only. An FX is also a Vocal effect when the file name or a folder has a word for a voice. The words are read from the name itself, so "Vocal chop FX_01" and "FX/Vocal Loop 02" count too. Rule versions raised once: name-parser/1.5, filename/1.5, folder/1.4.

**Words that count as a voice**, in any case, with any separator, and joined with a capital ("VocalFX", "FXVocal"): vocal(s), voc(s), vox, voxes, voice(s), choir(s), acapella(s) and its spellings, a capella, shout(s), chant(s), spoken, speech, dialogue, singer(s), singing, sung, whisper(s).

**Words that do not count:**

| Word | Reason |
|---|---|
| MC, MCs | often an artist or pack name; as a folder it would make every FX in the pack a Vocal effect, which is the reported fault. "MC" still gives the category Shout, as before |
| ragga, hype | styles as well; they still give Shout, as before |
| chop, phrase | also used of breaks and melodies |
| "vocalfx", "voxfx" in small letters, as one word | read as one unknown word; the old rules gave it no Vocal effect either |

**An error on the way.** The first version (9de1bcfb) read the voice only from the matched category, so "Vocal chop FX_01" and "FX/Vocal Loop 02" lost Vocal effect. The comparison test had not looked for this; writing out the list of changes showed it. The test now decides by its own reading of the name what says a voice. Run once against the rule of 9de1bcfb, it fails:

```
test cases:     1 |     0 passed |   1 failed
assertions: 22574 | 22020 passed | 554 failed

CHECK( was == now )   key := "Vocal chop FX_01"
  before: primary=vocals.chop categories=fx:0.600:filename,vocals.chop:0.700:filename,vocals.fx:0.650:filename
  now:    primary=vocals.chop categories=fx:0.600:filename,vocals.chop:0.700:filename
CHECK( was == now )   key := "FX/Vocal Loop 02"
  before: primary=loop.vocal categories=fx:0.450:folder,loop.vocal:0.700:filename,vocals.fx:0.488:folder
  now:    primary=loop.vocal categories=fx:0.450:folder,loop.vocal:0.700:filename
```

**Every changed outcome.** 3,745 names were compared (`tests/unit/NameRulesCorpus.h`): 1,916 changed, each only by losing the label Vocal effect; 679 Vocal effects with a voice are exactly as before; none is new. All 1,916 are listed, before and after, in [changes-1.4-to-1.5.txt](../../../../tests/unit/fixtures/name-rules/changes-1.4-to-1.5.txt), and the test holds the rules to that list. These are made-up names, not a measurement of the owner's library.

**The existing library.** Raising the versions makes the app classify names again once, in the background, at the next start (`updateMetadata`). It decodes no audio and rebuilds nothing.

**Saved searches list fewer files after the first start.** A saved search "vocal fx" (also "vox fx" and "vocal") lists everything under Vocals. The earlier build filed every plain "FX" there, so those files were in it. After the first start they are under Sound effects, and the search no longer lists them. On the test library it goes from 1,501 files to 789. Of the 712 that go, 711 are now Sound effects.

**One file ends without a category.** "Offline FX_06.wav" on the test library: the person had rejected Sound effects for it, so when the mistaken Vocal effect goes, nothing is left. It follows from their own choice and is not changed. A category search does not find such a file; its name does.

**An edit during the update.** The measurement below first stopped with "database is locked": `updateMetadata` (`modules/sv_library/src/Stages.cpp`) left a read open between its batches, so an edit made meanwhile stopped it. Corrected, with a test.

**Time.** 10,000 generated names took 18.3 to 20.6 s in four runs in this workspace, while ratings were being set; the median wait for a rating was 3.5 to 7.7 ms and the longest 175 ms. This says nothing about a Mac.

**Offline drives.** Files on a drive that is away are updated too: their names are in the library database, so no disk is read. The update never changes a file's status, so none becomes "missing".

**Other single words with the same weakness (found by the audit, not changed).** Each names a specific category by one general word:

| Word | Is filed as | Also means |
|---|---|---|
| distorted | Distorted bass | any distorted sound (kick, guitar) |
| electric | Electric bass | electric guitar or piano |
| acoustic | Acoustic bass | any acoustic instrument |
| analogue, analog | Analogue bass | any analogue synth |
| acid | Acid bass | the pack name "ACID LAB", acid leads |
| fm | FM bass | any FM sound |
| chop | Vocal chop | a chopped break |
| phrase | Phrase (under Vocals) | a musical phrase |
| hit | Impact and Stab | any one-shot |
| full, top, kit | loop categories | many things |

**Commits.** 32639819, 65ad6114, 4f643c40, 4b21e682, 12b4bcb7, 6a5600fa, 26f8e282, e16b83e9, 6faa9d37, f9badbee.

**Tests.** `test_owner_findings.cpp`: the rule, the comparison above, existing files keeping your values with audio unread and files unchanged, an interrupted update, offline files, edits during the update. `test_backup_acceptance.cpp`: a populated library, everything you set, cleared, rejected or locked unchanged. Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** Anything on a Mac. The owner's own library and pack names.

**Owner retest.**
1. Start the app once and leave it open. The first start checks every file name again, once, in the background. Everything you chose yourself is kept.
2. Look at Amun Re FX_01 and the others in "09 FX". They are Sound effects.
3. Look at a vocal FX you know. It is still a Vocal effect.
