# SV-BETA-017: long menus need scrolling

**Symptom.** Finding a category meant scrolling about 80 entries.

**Cause.** The category field was a plain drop-down.

**Change.** `SearchCombo` (`app/gui/SearchCombo.{h,cpp}`, rules in `MenuSearch.h`): the menu opens with a search field. Typing filters it whatever the case; a match is shown under its parents, with everything below it, and the best match is highlighted. Up, Down, Page Up and Page Down move, Return chooses, Escape or a click outside closes without a change. Typing a letter while the field has the focus opens it. The chosen entry has a tick. Up to five recent categories are listed first, for this session only.

**Not covered.** The Type menu (nine entries) and the menus of the smart folder editor are plain drop-downs still.
