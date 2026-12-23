<!-- The owner's message of 23 December 2026, 14:26 UTC, as received (decision D-59). -->

# SONIC-VAULT — Next Development Directive
## Owner Acceptance, Organisation Redesign and Integrated Creative Workflow

**Date:** 23 December 2026  
**Owner-tested baseline:** `3e40c8d6`  
**Milestone:** 0.2.0 Integrated Beta Test 1

This directive supersedes the previous corrective development instructions for this next cycle. Preserve all existing approved features, engineering requirements and roadmap commitments.

## 1. Owner acceptance results

The owner has completed five stages of acceptance testing on the reference Apple Silicon Mac.

| Test area | Result |
|---|---|
| Search and selection | 8/8 PASS |
| Categories, root notes and duplicates | 9/9 PASS |
| Sample editor and processing | 13/14 PASS |
| Ableton, Finder and MIDI | 8/8 PASS |
| Collections, pack builder and interface | 10/10 PASS |
| Total | 48/49 PASS |

Stereo width is the only unconfirmed check within this acceptance campaign.

The following are now owner-confirmed:

- Exact filename and tag searches.
- Tempo range searches.
- Shift-click and Command-click selection.
- Multiple sample operations.
- Double-click opening the editor.
- Correct generic FX categorisation.
- Searchable category menus.
- Manual root-note editing.
- Conflicting root-note acceptance.
- Analyse Selected Samples.
- Exact duplicate identification and review.
- Editor playback and looping.
- Start and end marker adjustment.
- Slice creation, editing, removal and undo.
- Independent Save As variations.
- Exporting unsaved processing changes.
- Processed audio drag-and-drop into Finder and Ableton.
- Simultaneous Ableton and SONIC-VAULT playback.
- MIDI hot-plugging and velocity.
- Collection persistence.
- Multi-sample pack export.
- ZIP export.
- Original sample protection during the tested workflows.
- Larger interface setting.
- Removal of obsolete Phase 3 messages.
- Application stability during the test session.

Update the acceptance register, defect register, roadmap and live checkpoint.

Do not mark excluded or untested functionality as approved.

Preserve `3e40c8d6` as the known owner-tested baseline. Do not introduce regressions into these working features.

---

## 2. Stereo width engineering investigation

The owner cannot hear a significant difference between narrow and wide stereo settings.

Investigate the complete processing chain rather than relying exclusively on standalone mathematical tests.

Review:

- Real-time parameter updates.
- Processed playback routing.
- Original and processed A/B switching.
- Processing-stage enable and bypass behaviour.
- Stereo channel handling.
- Render cache invalidation.
- Exported WAV processing.
- Gain compensation.
- Clipping protection.
- Consistency between real-time playback and offline rendering.

Use deterministic DSP-Lab stereo fixtures.

Measure:

- 0%.
- 25%.
- 50%.
- 100%.
- 150%.
- 200%.

For conventional mid/side width processing, verify:

- 0% produces identical left and right channels.
- 100% preserves the original stereo signal within the agreed tolerance.
- Intermediate settings correctly scale the side component.
- 200% doubles the side component before separately specified gain or clipping protection.
- Mono input produces a clear processing refusal.
- Original audio is never silently presented as processed audio.
- Real-time playback and exported audio are consistent.

Use genuinely stereo material as well as deterministic fixtures.

Provide numerical measurements, regression tests, root-cause analysis and DSP-Lab evidence to ChatGPT for independent review.

Do not close this defect until the evidence supports closure and the owner has retested any necessary correction.

---

## 3. Libraries — native Finder drag-and-drop

Add native macOS folder drag-and-drop into the Libraries area.

Support:

- Dragging a single folder from Finder.
- Dragging multiple folders simultaneously.
- Recursive registration of nested subfolders.
- Automatic scanning and indexing.
- Scan progress and cancellation.
- Identification of existing registered folders.
- Overlapping root-folder detection.
- Prevention of duplicate indexing.
- Offline and unavailable folder handling.
- Clear visual drop-target feedback.
- Meaningful error reporting.

Preserve the existing Add Library workflow.

Libraries must reference physical source folders, not unnecessarily duplicate their contents.

Nothing may automatically move, rename, overwrite or delete original audio.

Preserve all existing library registrations, metadata, ratings, favourites and analysis.

---

## 4. Dedicated Groups workspace

The current placement of Groups beneath samples or within Sample Collections is not acceptable.

Create a dedicated Groups workspace with its own navigation entry.

Clearly separate the following concepts:

| Area | Purpose |
|---|---|
| Libraries | Physical source folders |
| Collections | Virtual selections of samples |
| Groups | Personal hierarchical sample and project organisation |
| Pack Builder | Creating and exporting sample packs |

Groups must have their own area rather than being placed underneath Sample Collections.

Reuse the established organisation database and virtual reference architecture where possible. Do not introduce competing databases or duplicate sample records unnecessarily.

### 4.1 User-defined collapsible dividers

The owner must be able to create named dividers that define separate regions inside the Groups workspace.

Example organisation:

```
GROUPS

▼ Jungle Samples
    ▼ Breaks
        Amen
        Think
        Other Breaks
    Pads
    Reese Bass
    Atmospheric FX

▼ Next Track
    Drums
    Bass
    Pads
    FX
    Edited Samples

▼ Drum Library
    Kicks
    Snares
    Hi-Hats
    Percussion

▶ Speed Garage Samples

▶ Future Projects
```

These names are illustrative only.

Do not hard-code them or automatically create them.

Every divider must support independent expansion and collapse.

### 4.2 Nested folders and organisation

Provide:

- Add divider.
- Add folder.
- Add nested subfolder.
- Rename.
- Duplicate.
- Delete.
- Move.
- Copy.
- Manual drag-and-drop reordering.
- Individual collapse and expand.
- Custom colours.
- Custom PNG icons.
- Persistent hierarchy and ordering.
- Persistent expanded and collapsed states.
- Dragging single and multiple samples.
- Dragging original or edited virtual samples.
- Moving or copying sample references between folders.

Do not introduce arbitrary small limits on folder count or nesting depth. Apply justified technical resource and recursion safeguards.

Moving or deleting a virtual folder must never move or delete source audio.

### 4.3 Custom PNG images

Every divider, folder and nested subfolder must support an independently assigned user-imported PNG icon.

For example:

- Jungle Samples: lion or Jamaican flag.
- Breaks: vinyl record.
- Pads: synthesiser.
- Next Track: custom project artwork.

Provide:

- Import PNG.
- Preview.
- Replace.
- Remove.
- Reset to default.
- Drag-and-drop assignment of PNG files where appropriate.

Respect image transparency and aspect ratio.

Store imported PNG assets inside managed SONIC-VAULT application data.

Moving or deleting the externally imported PNG must not break its assigned icon.

Include custom icons and their references in appropriate organisation backup and restore operations.

Validate image sizes, decoding safety and resource limits.

### 4.4 Migration and preservation

Before implementing the new Groups organisation:

- Review the existing organisation architecture.
- Identify existing group, collection and folder relationships.
- Design a safe migration if required.
- Preserve all existing virtual samples, recipes, references, colours, icons and metadata.
- Ensure existing collections continue working.
- Provide migration and rollback tests using a populated database.

No original audio may be modified.

---

## 5. Integrated Sample Editor — Save & Add

This is a major workflow requirement.

The owner must be able to edit a sample and immediately add the processed variation to a project folder, collection or sample pack.

### 5.1 Example workflow

The owner:

1. Finds a four-bar jungle break.
2. Opens it in the Sample Editor.
3. Repitches the break.
4. Crops the required section to two bars.
5. Applies any other available processing.
6. Names the resulting variation.
7. Saves it directly into:

```
Groups / Next Track / Breaks
```

The edited two-bar version must appear inside the destination.

The original four-bar sample must remain completely unchanged.

The owner must not be required to manually export a WAV into Finder and then re-import it.

### 5.2 Editor interface

Add a clearly accessible Save & Add workflow inside the editor.

Provide:

- Variation name.
- Searchable destination selector.
- Groups.
- Named dividers and nested folders.
- Collections.
- Pack projects.
- Recently used destinations.
- Create new destination folder.
- Save & Add button.
- Cancel.

Remember the most recently used destination where appropriate, without automatically adding unrelated future edits to it.

The owner must be able to choose the destination without leaving the editor.

Retain the current Save, Save As and Export Audio functionality.

Do not create multiple confusing controls with overlapping behaviour.

Include the proposed workflow in the GUI approval package.

### 5.3 Independent virtual samples

By default, Save & Add must create an independently editable virtual variation containing its own processing recipe.

The virtual variation references the original source audio without changing it.

Editing the new variation must not alter:

- The physical source sample.
- Other independently saved variations.
- Other project samples referencing the same source.

Preserve the established distinction between independent variations and explicitly linked references.

Make the difference clear in the interface.

### 5.4 Drag-and-drop integration

Allow the processed sample to be dragged directly from the Sample Editor into:

- Groups.
- Named dividers where appropriate.
- Virtual folders and nested subfolders.
- Collections.
- Pack projects.
- Finder.
- Ableton and compatible external applications.

Internal drag-and-drop should create or reference a virtual variation.

External drag-and-drop must deliver the correctly rendered audio file.

Do not export or drag an original sample when the user expects its processed variation.

Preserve the current successful Finder and Ableton drag-out behaviour.

### 5.5 Virtual sample visibility

Saved edited samples must be clearly distinguishable from original samples.

Within Groups, Collections and Pack Projects, display appropriate information:

- Variation name.
- Virtual or edited status.
- Processed duration.
- Relevant BPM and root information, where established.
- Original source reference.
- Availability.
- Processing recipe.

Double-clicking an edited variation must reopen that variation with its saved recipe.

Double-clicking an original must provide a clear and predictable way of editing the original source non-destructively rather than unexpectedly opening an unrelated saved variation.

Submit any revised editor-opening behaviour for owner approval.

### 5.6 Pack export integration

A pack containing original and virtual samples must correctly distinguish between the two.

When exporting:

- Original samples should be copied or converted according to the selected profile.
- Virtual samples must be rendered using their saved processing recipes.
- Rendered audio must reflect the edited duration, pitch, crop and effects.
- Filenames must use the intended variation names.
- Loop and root-note metadata must remain correct where applicable.
- Missing or unavailable sources must be reported.
- Unsupported processing stages must not be silently bypassed.

Avoid unnecessary physical copies during ordinary virtual organisation.

Create rendered files when needed for playback, export or external drag-and-drop, using the established rendering and cache architecture.

### 5.7 Acceptance scenarios

Test all of the following:

- Original and edited versions of the same source in one folder.
- Multiple independent edits from one source.
- Saving edited audio to a nested project folder.
- Creating a destination from the editor.
- Reopening a saved variation.
- Persistence after restarting SONIC-VAULT.
- Moving and copying virtual variations.
- Mono and stereo sources.
- Mixed original and virtual sample packs.
- Exporting processed variations into Ableton.
- Missing source-file handling.
- Undo and redo of organisation operations.
- Source-file integrity.

Mandatory end-to-end scenario:

Take a four-bar jungle break, repitch it, crop it to a two-bar variation, name it, Save & Add it to the Next Track / Breaks folder, audition it, restart the application, reopen and export it as part of a sample pack.

Verify that the original source remains byte-for-byte unchanged and that the exported file contains the intended processing.

---

## 6. Pack Builder — editable pack name

The owner must be able to name a sample pack directly in the export window without creating a pre-named project first.

Add a prominent editable Pack Name field.

Requirements:

- Prefill from the collection or pack project where appropriate.
- Allow replacement with a custom name.
- Use the selected name for the exported folder or ZIP.
- Use the pack name in the manifest.
- Validate names against the destination filesystem.
- Preview the output name before export.
- Preserve collision protection.
- Allow cancellation before writing anything.

Example:

```
Pack name: Twisted Genetics Jungle Vol 01

Output:
Twisted Genetics Jungle Vol 01.zip
```

The pack name must be independent of individual sample filenames.

Do not rename original source audio.

Preserve existing device profiles and export checks.

The comprehensive pack metadata editor, artwork, naming templates and batch variation workflows remain on the roadmap.

---

## 7. GUI design and proof of concept

Maintain the approved SONIC-VAULT Modular Dark visual language.

Provide one consolidated interactive HTML proof of concept covering:

1. Separate Libraries, Collections, Groups and Pack Builder navigation.
2. Dedicated Groups workspace.
3. Named collapsible dividers.
4. Nested folders.
5. Custom PNG icon assignment.
6. Divider and folder context menus.
7. Manual drag-and-drop reordering.
8. Original and processed sample organisation.
9. Sample Editor Save & Add controls.
10. Searchable destination selector.
11. Creating a destination folder from the editor.
12. Edited sample identification.
13. Editable Pack Name field.
14. Mixed original and edited sample pack export.

Include an interactive demonstration of the creative workflow:

Edit a break → Save & Add → Next Track / Breaks → Select for export → Name pack → Export.

Show expanded and collapsed folder states.

Preserve the current approved sample browser, editor and audition-bar designs except where explicitly required by this directive.

Do not replace existing screenshot baselines without owner approval.

GUI-independent engineering may continue while the visual design is reviewed.

---

## 8. Outstanding engineering reviews

Prepare or update review evidence for ChatGPT covering:

- Stereo width.
- Short-loop BPM detection.
- Slice sensitivity.
- Similarity duration filtering.
- DSP-Lab verification findings.
- Review 04.
- Outstanding architectural decisions relevant to this work.

Short-loop BPM detection must remain disabled by default until independent acceptance.

Do not weaken tests, measurement criteria or acceptance thresholds.

The owner is not responsible for investigating algorithmic correctness that can be measured objectively.

---

## 9. Parallel development and efficiency

Use parallel development where file ownership and dependencies allow.

Recommended workstreams:

| Stream | Responsibility |
|---|---|
| A | Library folder drag-and-drop and indexing |
| B | Groups architecture, hierarchy, dividers and PNG icons |
| C | Stereo width investigation and DSP-Lab validation |
| D | Pack naming and export integration |
| E | Sample Editor Save & Add and virtual variation integration |
| Lead | Architecture, integration, migration, review and regression protection |

Adjust worker count dynamically to avoid unnecessary resource use.

Shared contracts between Groups, the Sample Editor and Pack Builder must be agreed before incompatible implementations are created.

Use existing components wherever appropriate.

Do not rewrite working subsystems unnecessarily.

Do not wait for GUI approval before starting unrelated engineering investigations, architectural preparation or measurement work.

Run local regression checks during development and consolidate the corrections into one integrated candidate.

Avoid repeated downloadable Mac builds for individual workstreams.

---

## 10. Regression protection

Protect all 48 owner-confirmed acceptance checks.

Particular attention must be given to:

- Search accuracy.
- Multi-selection.
- Category classification.
- Root-note overrides.
- Duplicate review.
- Sample Editor transport.
- Slicing and markers.
- Non-destructive editing.
- Save As.
- Processed audio export.
- Ableton and Finder integration.
- MIDI hot-plugging.
- Collection retention.
- Multi-sample packs.
- ZIP export.
- Application responsiveness.
- Existing appearance and scaling.
- Original source audio integrity.

Add new regression tests for the functionality in this directive.

Do not reopen or redevelop working functionality without a demonstrated technical need.

---

## 11. Delivery requirements

Provide:

1. Updated master roadmap.
2. Updated acceptance register.
3. Updated defect and feature registers.
4. Consolidated interactive GUI proof of concept.
5. Architecture and data-model changes.
6. Stereo width root-cause report.
7. DSP-Lab measurement evidence.
8. Virtual variation workflow evidence.
9. Database migration and recovery evidence.
10. Regression test results.
11. Relevant commit references.
12. Independent engineering review package.
13. One consolidated downloadable Mac DMG after required approvals.
14. DMG SHA-256 checksum.
15. Focused owner retest checklist.

Record planned, implemented, automatically verified and owner-accepted functionality separately.

Maintain one live recovery checkpoint containing current workstreams, progress, outstanding decisions and next actions.

---

## 12. Standing instructions

- ChatGPT remains the independent engineering authority and technical reviewer.
- Claude remains the primary software developer.
- The owner retains final product and release approval.
- Protect the existing tested baseline.
- Preserve all existing user data.
- Keep source audio read-only.
- Do not modify shared DSP-Lab or Paula's Revenge production code without separate authorisation.
- Do not run builds on the owner's Mac without permission.
- Do not merge into main or declare commercial release readiness without owner approval.
- Retain all outstanding roadmap features.
- Avoid unnecessary procedural delays.
- Ask the owner only for decisions that genuinely require owner input.
- Continue parallel engineering work wherever it is safe to do so.

Begin now with the consolidated GUI proof of concept, independent DSP investigations, architecture preparation and parallel development of approved GUI-independent functionality.

Report an evidence-based estimate for the next integrated build and identify the critical path.