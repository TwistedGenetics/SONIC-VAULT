# SV-BETA-009: generic FX filed as Vocal effect

**Symptom.** "Amun Re FX_01.wav" and others in "09 FX" were categorised Vocal effect.

**Cause.** `Vocabulary::load` (`modules/sv_library/src/NameParser.cpp`) lets the last word of a category's slug name it. `vocals.fx` ends in "fx", so "FX" meant both Sound effects and Vocal effect, and the more specific one won.

**Change.** "FX" names Sound effects only. Vocal effect is added when the name or a folder also has a word for a voice ("Vocal FX", "Vocals/FX"); "ragga", "hype", "mc", "chop" and "phrase" do not count as a voice, because they also name styles and edits. Rule versions raised in the same commit: name-parser/1.5, filename/1.5, folder/1.4.

**The existing library.** Raising the versions makes the app classify names again once, in the background, at the next start (`updateMetadata`). It decodes no audio and rebuilds nothing.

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
