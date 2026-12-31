# Plan: what is left after the next beta

31 December 2026, D-77. For the owner and ChatGPT. It covers Phases 2 to 8 of the [approved roadmap](../registers/roadmap.md). **Nothing new is added.** There are no dates and no percentages.

It starts after 0.2.0 Integrated Beta Test 1. Before that come the next Mac build, your test and the open Mac faults ([milestones M2 to M4](review-14/MASTER-ROADMAP.md)). Not planned here because they are already in work: filter, transient shaper, Break view, Break Out and Classic Akai. What is built: [feature status](../registers/feature-status.md). Tests on hardware (8) and release work (11) stay postponed, as you decided in D-51, until you start them.

## Rules for every package

- **You see a picture first.** No visible change is built before you approve a mock-up.
- **ChatGPT sees the rules first.** Every new sound process gets written pass and fail limits before it is coded.
- **Mac builds are shared.** Almost everything can be built and tested on Linux without cost. Each package then needs a check on a Mac. Several packages can share one paid build, and only you can approve it.
- **Finished means:** the automatic tests pass, a Mac has run it, ChatGPT has seen the evidence, and you have accepted what you can see or hear.

## The order, and why

1. **Safety first.** Later packages change many samples at once. You must be able to go back.
2. **Then daily work and breaks.** They follow your list of priorities. Only REX2 needs a licence check.
3. **Then sound and tempo.** Tempo in the whole app must exist before the reference track.
4. **Packs before devices.** A device file is a pack in another form.
5. **Sample recognition needs your ears.** It cannot be proved without samples that you have named.
6. **Release work comes last,** because it tests everything together.

## The packages

"Start now" means: hidden work only, with no licence and no cost.

| # | Package: what you get | Depends on | Who decides what | Start now, without you | Needs from you | Main risk | Proved finished when |
|---|---|---|---|---|---|---|---|
| 1 | **Safety net.** Named snapshots you can go back to. A safe mode that changes nothing. Finding a moved file by hand. Backups that carry your edited samples. A broken file can no longer stop the app | nothing; its acceptance waits for Phase 1 | You: screens; whether backups carry edited samples (Q74). ChatGPT: backup format | **Yes:** snapshot engine, separate reading process, rules for finding files | Mock-ups | A restore that loses something | Every kind of your data survives save and restore; originals stay the same byte for byte; killing the reading process does not stop the app |
| 2 | **Faster daily work.** Quick-tag keys, command palette, Recently added, Recently played and Unclassified, saved layouts, density, movable columns, pause for one library, use history, source and licence notes, recognised packs, a place for all edited samples | 1, for big changes | You: screens, keys, where edited samples appear (Q6) | **Yes:** pack recognition, use history, list of commands | Mock-ups | Too many new things on the screen | Each key changes only its own field and can be undone; each action writes one local record, which can be cleared |
| 3 | **Breaks, complete.** Slices to tempo, a view of what was made from what, hits collected from several breaks, REX2 files | Break view and Break Out accepted | ChatGPT: limits for slices. You: how it sounds; REX2 after its licence is read | **Yes:** slices research (running), data for the origin view, reading the REX2 licence | Hits marked in four breaks, some REX2 files, mock-ups. Collecting by drum type needs 9 | Clicks at slices; the stress test **fails** today | The limits fixed beforehand pass on breaks never used before; then you listen |
| 4 | **Sound shaping.** Compressor, saturation, soft clip, volume envelope, DC removal, mono export, the S950 and Amiga styles | Filter and shaper settled | ChatGPT: the formulas. You: screens; the rate for S950 and Amiga (C-16) | **Yes:** written specifications and test signals | Mock-ups, listening | A sound that is right by numbers and dull to the ear | Measured against an independent calculation; the same result each time; you accept the sound |
| 5 | **Tempo in the whole app.** Project tempo, half and double time, loops in time while you browse, metronome, playing long files to the end, waveforms coloured by frequency | 3, for breaks in time | You: screens | **Yes:** the timing engine, reading long files from disk | Mock-ups, a listening check in your studio | Dropouts on a slow drive | Loops stay in time; the audio thread never waits; long files play through |
| 6 | **Clean time stretch.** Length without pitch, and pitch without length | none; it holds up nothing | ChatGPT: the test. You: any purchase | **Yes:** measuring with the candidates already in the test area | Money or a licence only if a paid library is wanted; listening | **No candidate passes today.** The answer may be "not good enough" | One passes the fixed limits and a blind listening test. If none does, it stays off |
| 7 | **Sample packs, complete.** Pack details, artwork, name templates, many pitches at once, demo previews, file operations on originals with a question first | 1; source notes from 2 | You: screens; whether the app may move originals at all (R-22) | **Yes:** templates and preview renders without a screen | Mock-ups, artwork | Moving an original by mistake | A test pack is built, exported and read back; planted faults are found; no file moves without a yes |
| 8 | **Files for your samplers.** MPC, M8, Polyend Tracker, Push 3, P-6 | 7 | You: which device first | **Partly:** checks against public descriptions | Reference files from your devices, and your time at them | A format that is only guessed | Each kit loads on the real device. Until then it stays "untested" |
| 9 | **Recognising samples by sound.** Fast review with keys, a comparison of two models, better pitch and key, drum types, learning from your corrections if you want it | 1 (snapshots); quick-tag keys from 2 | You: the start, the model download, the learning. ChatGPT: the test | **Yes:** test tools with made-up sounds; model manager without a model | About 500 of your samples, named by you; mock-ups. They stay on your Mac | It takes your time; the models may know little about jungle | Results on samples the model never saw are written down and you accept them; your own values are never changed |
| 10 | **Similar sounds, complete.** Better matches, near duplicates, search in plain words, playing against a reference track, very large libraries | 9 (model), 5 (tempo) | You: what counts as similar. ChatGPT: length rule, limits | **Yes:** less memory at a million sounds | Your verdict on search results; mock-ups | Wrong duplicates: 7 of 100 were right in a made-up test | Quality is measured on your verdicts; speed and memory at a million are written down |
| 11 | **Ready for release.** Speed on your Mac, a long test, manual, licence list, macOS 13, signing if you want it | 1 to 10, or those you choose | You: which packages must be in, and the release itself | **Yes:** licence list, manual text, crash drills | Your Mac for measurements; money for signing; a Mac with macOS 13 | Late surprises on a real Mac | Every line of the release list is signed by you; no critical fault is open |
| 12 | **Extras.** Recording through outside hardware, Finder tags | 1, 3; for tags also file operations from 7 | You: whether at all | No; nothing depends on it | Your interface and a cable; mock-ups | Feedback; changing Finder tags by mistake | Timing right to one sample; audio stays byte for byte the same |

## What can start now

This work needs no decision from you, shows nothing in the app and costs nothing. The best three to begin with:

1. **Package 1:** the snapshot engine and the separate reading process. They protect your library, and other packages wait for them.
2. **Package 4:** specifications for the compressor and saturation. ChatGPT can review them while you test the beta.
3. **Package 3:** the slices research that is already running, and reading the REX2 licence.

Two limits. Work on the next Mac build comes first. A new library of someone else may be tried only after its licence is in the [licence register](../registers/licence-register.md).

## What waits for you

The order can change: 7 and 8 do not need 4 to 6, if you want packs for the MPC first.

- **Mock-ups:** packages 1 to 5, 7, 9, 10 and 12.
- **Money, only if you want it:** a paid stretch library (6), signing by Apple (11), any paid Mac build.
- **Licence:** REX2 (3), stretch libraries (6), learned models (9).
- **Your samples or devices:** breaks (3), sampler files (8), about 500 samples (9), verdicts on search results (10).
