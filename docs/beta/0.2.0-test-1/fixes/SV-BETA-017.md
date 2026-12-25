# SV-BETA-017: long menus need scrolling

**Symptom.** Finding a category meant scrolling about 80 entries.

**Cause.** The category field was a plain drop-down.

**Change.** `SearchCombo` (`app/gui/SearchCombo.{h,cpp}`, rules in `MenuSearch.h`): the menu opens with a search field. Typing filters it whatever the case; a match is shown under its parents, with everything below it, and the best match is highlighted. Up, Down, Page Up and Page Down move, Return chooses, Escape or a click outside closes without a change. Typing a letter while the field has the focus opens it. The chosen entry has a tick. Up to five recent categories are listed first, for this session only.

**Not covered.** The Type menu (nine entries) and the menus of the smart folder editor are plain drop-downs still.

**Commits.** 7e76829a, c8e6dd1d.

**Tests.** `test_owner_findings.cpp`: finding, parents and children, highlighting. Self-test: typing, the arrow keys, Return and Escape in the real menu. Results are implementation-reported, from the development workspace (Linux, `gui` build). Self-test: the integration self-test, 121 checks, 0 failed. Full suite: 775 passed, 4 skipped and 4 failed of 783 at f9badbee. The skipped tests are #12, #149, #442 and #512 (SQLite pin, unwritable folder, read-only export folder, disk full). The four failures are the known intended ones (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report).

**Not verified.** Anything on a Mac, including how the keys behave there.

**Owner retest.**
1. Select a sample, click Category and type "sound". Sound effects is highlighted, with what is under it.
2. Press Return. The sample has that category.
3. Open the menu again and press Escape. Nothing changes.
