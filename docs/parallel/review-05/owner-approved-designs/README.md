# D-61 — Owner-approved workflow direction (24 December 2026)

Jamie confirmed agreement with the proposed new workflows. These four mock-ups accompany the [independent Review 05 and owner retest](../INDEPENDENT-REVIEW-D61-OWNER-RETEST.md).

**Status:** Owner approval of interaction direction; illustrative design references, not screenshots of a running build or pixel-exact specifications. Match the existing SONIC-VAULT theme, spacing, fonts, actual custom PNG icons and established controls. Do not replace the already approved overall layout or regress the 20 passing owner tests. This is not authorisation for a paid build, merge to main, release or install.

## 1. Groups and nested folders

![Groups layout and per-node add controls](groups.png)

- Keep Groups separate from Libraries / sample Collections and accessible during sample browsing and dragging.
- Add a small + at the right of each divider and each nestable folder, consistent with the main Groups +. Add a child to the clicked node, not the root. Support arbitrary existing nesting and persist ordering, icons and expansion state.
- Ensure drag-hover expansion has a deliberate delay and does not lose the drop target. Test collapsed destinations, nested folders and multiple samples.
- Use square transparent PNGs; 512 × 512 is a recommended source size, not a claim about the native icon dimensions. Scale proportionally to the same displayed size as built-in icons; confirm actual UI metrics and Retina scaling.

## 2. Divider / folder pack export

![Context menu with sample pack export](export.png)

- Right-click a divider or folder → Export as sample pack…; recursively collect its samples and edited variations, prefill the pack name from the node, allow renaming and run the existing export preflight.
- Recommended default: preserve the relative folder hierarchy, optionally flatten. The separate “Export folder structure…” row in the mock-up is illustrative and is not a separately requested feature; do not implement a redundant action without justification.
- Never change source files. Render the correct saved recipes and resolve missing/offline sources explicitly. Handle collisions and show the export count before writing.

## 3. Save & Add destination chooser

![Hierarchical destination tree](destination.png)

- Present the same hierarchy and indentation as the main Groups tree: named dividers followed by expandable nested folders, with actual custom icons. Keep Groups distinct from Collections and Pack projects.
- Add child folders with explicit + actions; choosing an existing destination alone creates no folder and writes no audio.
- Highlight the selected destination and show its full breadcrumb. The final confirmation completes Save & Add using the intended name and independently saved variation; cancellation must not silently commit or mutate the source.

## 4. Original-source access and transport handoff

![Editor original-source navigation](editor.png)

- Stop the existing browser audition on entering the sample editor. The editor opens stopped, even if a sample was playing.
- Provide a clear way to locate the original sample in the main library and open it separately without discarding unsaved variation changes; preserve A/B preview. Reveal in Finder is a recommended convenience; source remains read-only.
- Explain actual recipe/database and rendered-audio storage locations, distinguish virtual variants from external exports and make storage discoverable; do not hardcode speculative paths.

## Outstanding independent engineering gate

Stereo width at 0%, 200% and during playback failed owner acceptance in build 1c54aa3e. This issue is not closed by the design approval. Measure the actual rendered and preview signal path with a deliberately wide stereo fixture; verify 0%, 100%, 200%, live response, mono handling, source protection and exported audio. Report any failed or skipped tests. Do not treat a UI value change as DSP evidence.

See [combined HTML reference](owner-workflow-reference.html) for a browser-readable overview. Follow existing review gates and provide evidence before asking Jamie to retest.
