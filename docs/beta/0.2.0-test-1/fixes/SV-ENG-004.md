# SV-ENG-004: Review Duplicates said a file was in a disabled library when it was not

State: corrected; tests of the corrected build are pending. Branch `integration-work/fix-E2`. Implementation-reported. Found by the review of the combined tree; never in a build the owner
has.

**Symptom.** For two copies of a track, a DJ mix or a reference-music file, Show in Browser said "This file is no longer in an enabled library",
which was untrue, and Open in Editor did nothing more. The same for an offline copy while "Hide files that are offline" was on. From the Review
tab, "Review" stayed lit over the All Samples list.

**Cause** (at `750bb397`).
- `app/Main.cpp:2742` always went to All Samples, which leaves music out (`modules/sv_search/src/Search.cpp:230`) and offline files when they
  are hidden (`:235`), while the duplicate groups list both. Any row not found got the one message.
- `app/Main.cpp:2735` opened the editor only after the row had been found.
- `MainComponent::showTab` did not set the lit tab; only a click on the tab itself did (`app/gui/Panels.cpp:310`).

**Change.**
- `AppModel::placeToShow` finds where the file is listed: All Samples, else its own library. When neither lists it, it says which is true:
  disabled library, hidden because it is offline (with where to change that), or no longer in the library.
- When a file cannot be shown, the browser's source, search words and selection stay as they were. "Hide files that are offline" is never changed.
- Open in Editor opens by the file's identity, whatever the browser lists. A file on a drive that is away gives the editor's own message.
- A command that shows a tab lights it. What each tab keeps (SV-BETA-011) is unchanged.
- The Similar tab's Show in Browser takes the same path. That tab has no Open in Editor button.

**Commits.** `80cc6370` (failing checks, behaviour unchanged), `92565db6` (correction).

**Tests.** In `--similarity-selftest`, through the application's own main window and the real buttons.
- Before (`80cc6370`: the checks and a way to reach the window, behaviour as at `750bb397`; Linux, 22 December 23:28 UTC): 19 of the checks
  failed, each for a reason named above; 65 passed.
- After: pending.

**Not verified.** macOS. A real drive being unplugged: the test takes the library's folder away and marks it offline in the catalogue.
Reference-music libraries are left out by the same search rule as tracks, but only tracks are tested.

**Owner retest.**
1. Library > Review Duplicates, a pair of full tracks or mixes, Show in Browser: the file is selected in its own library.
2. On the same pair, Open in Editor: the editor opens on it.
