# Glossary

Terms used in the code, plans and reviews of pf2scribe (and pf2monster,
which shares `src/Rendering/`).

- **Layout**: a `PageLayout`, the document laid out onto pages. Built on the
  build thread, then read and painted on the GUI thread.
- **Render**: a finished layout together with what is shown beside it (the
  document's title, its first warning, its contents entries).
- **Render scheduler**: `RenderScheduler`, which decides when a layout is
  built and when its render is shown. It builds after edits pause, shows
  after a quiet spell, and only ever shows the newest build. It owns the
  build thread, which every layout it hands out keeps alive.
- **Quiet spell**: how long editing must have paused before a finished
  render replaces the one shown (300 ms in pf2scribe; 0 in pf2monster,
  which shows each build when it's done).
- **Trait row**: an item's traits drawn as a row of filled badges
  ("UNCOMMON", "MEDIUM", ...), owned by `TraitRow`. The parser writes a
  trait line; `TraitRow::build()` turns it into badges. A row a little too
  long for its line is squeezed (less space beside each badge's text);
  a longer one wraps between whole badges.
- **Contents entry**: one entry of the document's table of contents, from a
  `((Title))` / `((+Info))` marker at the end of a heading line ("+" for
  each level down). The parser lists them (`Document::toc`: text, level,
  source line); the layout adds where each heading landed
  (`PageLayout::contents()`), which is what the Contents panel and the PDF
  bookmarks use.
- **Favorite folder**: a folder the user added to the sidebar of the Open,
  Open Folder and Save As dialogs (`FavoritesFileDialog`, shared with
  pf2monster), to get back to it quickly. Listed below Computer and Home,
  which are always there. Avoid "bookmark" (the PDF's contents entries) and
  "shortcut" (Qt's word for any sidebar entry).
