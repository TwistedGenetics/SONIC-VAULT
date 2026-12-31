# The two failing reference pictures: cause

31 December 2026, D-74. Compared: `tests/gui/baselines/linux` with the pictures of `0b38ae2c` (1920x1200 run). Left the reference, right now. **No picture was replaced; both stay FAIL until the owner approves new ones.**

| Picture | What differs | Cause | Fault? |
|---|---|---|---|
| `main-grid-analysis` ([picture](pictures/a.png)) | "0.0000, estimated uncerta..." is now shown in full on two lines; the rows below stand lower | text that was cut now wraps | no |
| `main-grid-search` ([inspector](pictures/b.png), [top](pictures/c.png)) | the root note has its evidence card; "2.00 s" is not cut | root note evidence, wrapping | no |
| | search words are single tags with a cross; "+2" when there is no room; "Smart" | the search field of Phase 2 | no |
| | the first result is not drawn as selected; "1 selected, not in this list" | [SV-BETA-022](../../beta/0.2.0-test-1/fixes/SV-BETA-022.md): the selected sample is Amen_Break, and this search hides it. The inspector shows the first result, as before | no |

Small differences in all seven pictures (module rack and top bar) lie within the comparison's limit.
The references are from Phase 1. They also show the window before Groups had its own area (D-61), so the comparison still hides that area.

**Next:** new references of the window as it is, proposed to the owner with the joint candidate, before and after side by side.
