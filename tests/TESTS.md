# The tests

What each test program covers. All are built with `-DSCRIBE_BUILD_TESTS=ON`
and run by ctest (`tools/check.sh`), offscreen, with HOME and
XDG_CONFIG_HOME in the build directory. Update this list when you add a
test program or change what one covers.

## tests/VimTests/

- **VimEngineTests**: the cases in `engine_cases.txt`, whose expected
  results come from real Vim (`check_with_vim.py`), plus key-press tests.
  A fifth column marks a known gap (an expected failure). Whenever Vim mode
  changes, add a case there and run `check_with_vim.py --update`.
- **VimEditorTests**: the editor's right-click and Edit menus in Vim mode.

## tests/RenderTests/

- **RenderTests**: renders `samples/showcase.md` in every theme, with and
  without compact spacing, and checks what holds on any machine: no blank
  pages, every paragraph's last word on a page, every contents entry
  placed, every image found (`showcase-drake.png` loaded, none drawn as a
  placeholder; `PageLayout::images()`/`missingImages()`), identical pixels
  when built twice.
- **TraitRowTests**: badges squeezed before a row wraps, wraps between whole
  badges, badge colours, end caps; TraitRow on its own (build, fit and the
  squeeze limit).
- **BoxStyleTests**: box colours, sample vs note headings.
- **RenderSchedulerTests**: when builds start and show, stale renders
  dropped, cancelling, layouts keeping the build thread alive; fake build
  jobs behind a gate.
- **ContentsTests**: `PageLayout::contents()` (each entry's text, level,
  source line and place at its heading), PDF outline and pdfmark output.

All but RenderTests work on documents written in the test.
`RenderTestHelpers.h` is shared with pf2monster (see
`tools/renderingDrift.sh`), as are TraitRowTests, BoxStyleTests and
RenderSchedulerTests.

## tests/ParserTests/

- **ScribeParserTests**: blocks, boxes, sections, line handling, contents
  entries and their anchors.

## tests/AppTests/

One program each; `AppTestHelpers.h` opens the main window with clean
settings.

- **EditMenuTests**, **FindBarTests**, **ThemesMenuTests**, **PanelTests**,
  **SettingsMigrationTests**, **PreviewFindBarTests**.
- **RenderSchedulingTests**: quiet swap, newest text wins, theme/open shown
  at once, closing mid-render.
- **ContentsPanelTests**: TocPanel, clicks into the preview and editor,
  exported PDF bookmarks (read back with QtPdf when it's installed).
- **FileDialogFlowTests**: Open, Open Folder and Save As show the favorite
  folders (Qt's own dialog); Export PDF doesn't.

## tests/WidgetTests/

- **FavoritesFileDialogTests**: the file dialog with favorite folders (the
  saved list, the sidebar, adding, removing, dragging, Qt's own sidebar
  settings left as they were). Shared with pf2monster, like
  `src/Widgets/FavoritesFileDialog` (see `tools/renderingDrift.sh`; the
  settings organization name is a recorded difference).

## tests/RenderHashes/ (not run by ctest)

- `compare_renders.sh [COMMIT]` (default HEAD) builds RenderHashes against
  that commit's `src/` and against the working tree, hashes every page of
  frozen copies of `samples/*.md` in every theme, with and without compact
  spacing, and lists what differs (exit 0 when identical).
