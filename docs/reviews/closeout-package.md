# Phase 1 engineering closeout: review package

For ChatGPT, the independent reviewer of SONIC-VAULT, and for the owner. It records the owner's final report and decisions, and answers the instruction to reconcile the audition storage evidence. The owner's message was cut off after that instruction, so anything that followed it has not been acted on.

Everything here is implementation-generated: this repository's tests, CI runs and code reading. **None of it is independent verification.** Phase 1 is not accepted. When this package was written, Phase 2 was on hold; since the owner's authorisation of 1 December 2026 (D-29) it is developed in parallel, and its acceptance stays gated (note added 2 December 2026, Independent Review 01).

## The owner's final report

The owner's report was generated at 21:06:48 UTC on 1 December 2026 by build `862e9c3d77d9` (schema 7). The figures are as the owner gave them; the report file was not available here.

| Area | Result |
|---|---|
| Library | 10,264 indexed, 10,258 analysed, seven online libraries; 0 missing, pending or offline; 103.63 GB; 681.4 hours |
| Discovery | All seven folder walks complete; 0 unreadable folders; six newly discovered samples analysed |
| Storage | Internal APFS and external USB exFAT volumes identified correctly |
| Search | p95 9.1 ms across six queries |
| Audition | 41 auditions; selection to first audio block p95 18.9 ms; 0 underruns; **all 41 attributed to internal storage** |
| Waveforms | 180 generations, 0 failures; 0 disk reads or decodes on the message thread; 0 rejected cache entries; 0 cache-file errors |
| Responsiveness | 0 intervals over 83 ms while scanning; one idle interval of 111.3 ms during menu tracking |

**Recorded as given by the owner:**
- the owner testing and the final waveform appearance are accepted;
- **D-28 is approved** (ADR-0009 is now Accepted);
- **SV-R38's physical-volume detection passed** on the reference Mac;
- SV-R35: no change; monitoring continues.

## SV-R38 closeout: the audition storage evidence

Full eight-part entry: [engineering register](../registers/engineering-issues.md#sv-r38-closeout-all-41-auditions-attributed-to-internal-storage).

**Cause.** An audition took the storage of **its library folder's volume**. The external volume was identified correctly, so three explanations fit the report:
- **(a) A folder link or Finder alias.** A file on the external drive was reached through one from a library on the internal disk (discovery follows both since SV-R42). **Defect, corrected.**
- **(b) An earlier session.** The external-drive auditions were made before the app was last started. The report did not say that its measurements cover one session. **Reporting gap, corrected.**
- **(c) Never played.** Those auditions never reached an audio block, so they left no record. The owner heard both drives, so this is unlikely. **Reporting gap, corrected.**

Also corrected: an audition whose first block was rendered between two polls was dropped when the next request replaced it. This affected either drive equally.

**Which explanation applied is not established.** The owner's existing report settles it, with no new test: its Volumes and Folder walks tables and two JSON fields (testing guide §19).

**Correction** (`d922c5b`, `74235b2`, `3241b47`):
- **File storage.** Each audition is attributed to the volume that holds its file. This is checked when the report is made, off the interface thread (`library::locateSampleFiles`, `platform::deviceOf`).
- **Report contents:**
  - auditions grouped by storage and by library and volume number;
  - counts of files on another volume, or not at their path;
  - every audition request, played or not, with the reason;
  - when the session began;
  - links and aliases followed in the Folder walks table.
- **Tests:**
  - a linked file on another file system (Linux `/dev/shm`);
  - an exFAT disk image beside a library on the startup disk (macOS; passed on the hosted Mac in 12.1 s);
  - a check in the interaction self-test.

## New finding SV-R44: files found through a Finder alias cannot be opened

**Status.** Established from the code, not yet by a test. Details: [engineering register](../registers/engineering-issues.md#sv-r44-files-found-through-a-finder-alias-are-opened-by-a-path-that-cannot-be-opened).
- **What works.** Discovery follows a Finder alias to a folder and the scan analyses its files through the resolved path.
- **What fails.** The app opens these files by *library folder / alias name / file*, a path through a file, which the system cannot open. Audition, waveform, drag-and-drop and Reveal in Finder fail for them. Folder links (symbolic links) are not affected.
- **Proposed correction.** Keep the resolved path with each such file (schema 8).
- **Not corrected here.** It means a schema change at closeout, so it is the owner's decision (E-91, KI-67).

## CI

- **KI-66 recurred once.** The push run of `561c659` had one Windows timing failure while running alone: p99 435 ms against 250 ms. It is recorded, not suppressed.
- **The Linux report self-test had not run since round 5.** It followed the screenshot comparison, which fails by design, so it was skipped. The macOS self-tests ran throughout. It now runs first (`af03754`). Two register entries that said it ran on Linux are corrected.
- **Closeout runs** (`af03754`: 46753462771 and 46753474988). macOS 141, Linux with ASan and UBSan 134 and Windows 129 tests pass. The macOS evidence and interaction self-tests pass, and the Linux evidence self-test passes again. Only the screenshot comparisons fail, by design. The DMG is in the pull request description.

## Screenshot baselines

D-28's approval allowed the baselines to be replaced from the new renderings. Those renderings also carry D-24's refinements V-1 to V-4, so the owner reviewed all seven views side by side with the previous baselines first. **The owner approved them on 1 December 2026.** The macOS and Linux baselines were then replaced from the closeout build's CI renderings (run 46753462771). The comparison itself was not changed.

## Asked of the reviewer

- **SV-R38:** confirm the reconciliation and the correction.
- **SV-R44:** confirm the finding and the proposed correction.
- **CI:** review the Linux self-test gap and the KI-66 recurrence.
- **Phase 1:** the closeout as a whole, for independent engineering acceptance.
