# Scribe for Pathfinder 2e (pf2scribe)

A native Qt6 / C++20 desktop version of https://scribe.pf2.tools/: write
Scribe markdown on the left, see Paizo-style pages on the right, export PDF.
Binary/CMake target `pf2scribe`, display name "Scribe for Pathfinder 2e".
Nothing may imply it's official or from Paizo or pf2.tools. GPL-3.0-or-later,
author handle "Vorthas"; every source file starts with:

    // SPDX-License-Identifier: GPL-3.0-or-later
    // Copyright (C) 2026 Vorthas

## PF2e apps (pf2monster, pf2scribe)
- C++/Qt. A new statblock field must be wired through model, editor, render, save/load and export. Build and run the test harnesses after changes.
- Statblock text follows Paizo style: inline ability labels after HP are lowercase (e.g., 'hardness 10', 'regeneration 15').
- When a user preference conflicts with AoN wording (e.g., Recall Knowledge, flat-check phrasing), ask rather than defaulting to AoN.
- For larger features, write a phased plan first. After implementing, update the plan and history docs.
- Test theming and appearance changes in the real environment (with QT_STYLE_OVERRIDE set), not only offscreen.
- `src/Rendering/` is shared with pf2monster (`../PF2eMonsterBuilderNative/src/Rendering/`): the two copies should stay similar if not identical. Treat every rendering change as a shared change: mark it as such in plans and reviews, and carry it to the other copy (or list it as a pending sync). App-specific files: PdfOutline here, Statblock there. `tools/renderingDrift.sh` (run by check.sh) lists where the copies, and the RenderTests files copied with them, differ; a deliberate difference or pending sync is recorded with `--accept FILE`.

## Build and layout

- `./build.sh` (Release build in `build/`; extra arguments go to cmake).
  The user's `build/` is configured with `-DSCRIBE_EMBED_ALL_FONTS=ON`
  (embeds commercial fonts: that binary is never shared). The default embeds
  only `fonts/free/`. Re-run cmake after adding or removing fonts.
- `src/`: `main.cpp`, `MainWindow` at the root; `Rendering/` (ScribeParser,
  PageLayout, Theme, TraitRow, Fonts, ImageCache, PdfOutline), `Editor/`
  (CodeEditor, FindBar, ScribeHighlighter), `Widgets/` (PreviewWidget,
  PreviewFindBar, FileTree, TocPanel, ShortcutsDialog, IconBrowser),
  `VimEngine/`. Includes are relative to `src/` ("Rendering/PageLayout.h").
- `fonts/`: commercial fonts stay local (ignored by git); `fonts/free/`
  holds free fonts, each family with its own OFL license file;
  `fonts/Unused/` is neither loaded nor embedded. See `fonts/README.txt`.
- `samples/`: only `showcase.md` and `showcase-drake.png` are published;
  `bigTest.md` (the user's Zelda bestiary, ~10k lines, 234 images in
  `samples/Resource/`) is the main real-world test document. Never edit the
  user's markdown files.
- `tools/`: `Todo.txt` (the user's list; they rewrite it between rounds, so
  re-read it each session; dated short versions like `2026-10-05-Todo.txt`),
  `Optimizations.txt` (performance plan and dated MEASUREMENT LOG; add an
  entry when re-measuring), `scripts/` (extract_embedded_fonts.py,
  resize_image.sh, make_transparent.py). Todo files and Optimizations.txt
  are git-ignored.
- Next project: `../PF2eMonsterBuilderNative/` (monster builder; its own
  CLAUDE.md and plan). It copies code from here; don't change pf2scribe for
  it unless the user asks.

## How the user works

- One feature at a time, each tested before the next. They often want a
  plan and clarifying questions before any code ("read through and ask me
  for clarification"); notes for them go into the Todo file where asked.
- The user writes README.md themselves: suggest lines, never edit it.
- Keep the app lightweight: some extra memory for responsiveness is fine,
  gigabytes are not. Quote measured numbers for trade-offs.
- Goal: render very close to scribe.pf2.tools ("very similar, not 100%").
  Native-only extras are deliberate (text wrapping around sidebars and image
  outlines, boxes split across pages, themes, compact spacing, contents
  panel, PDF bookmarks, find in pages, and a stat block's plain info line
  under its traits sitting tight against the lines after it, as Paizo prints
  it, where the website leaves a gap; chosen 2026-12-08).
- Never push without the user saying so. No surprise deletions (no `rm` on
  their files or renders; write test output to fresh folders).
- Tests never touch the user's settings: `XDG_CONFIG_HOME` pointing at a
  scratch folder, organization name "PF2eScribeNativeTest".
- Don't change the Options/Settings menus (or other menus) beyond what was
  asked.
- Files from pf2.tools (its CSS, example.md, exports) have no published
  license: all rights reserved, never in the repository. Reading the site to
  match its rendering is fine.

## Technical lessons (read before touching these areas)

- Threads and fonts: `Rendering/RenderScheduler` (shared code) builds
  layouts on one long-lived std::thread while the preview shows the last
  one: generations, cancel flags, show after a quiet pause. Qt font
  engines/FreeType are per thread, so anything that reads or paints a
  background-built layout takes `textEngineMutex()` (a fair lock in
  PageLayout), and PDF export builds on the GUI thread. Every layout the
  scheduler hands out holds a reference to its thread, so the thread
  outlives every layout whatever order things are freed in. Breaking these
  rules caused FreeType segfaults.
- Lazy layout: Qt lays out ~1000 characters at once and the rest on a timer
  that never runs here. Any edit after setTextWidth, or geometry read, needs
  `frameBoundingRect(rootFrame)` first, or long stat blocks lose their end.
  Theme::finishLayout's order is load-bearing (moving the tab-stop edit
  earlier changed 213 pages to 209 on 2026-10-04).
- Fonts: FF Good Pro's files claim regular weight for every style and its
  italics lack the italic flag (Qt then slants them twice). Fonts.cpp's
  `hideBrokenInstalledFonts()` (fontconfig, before QApplication) and
  `fixStyleMetadata()` repair both, for fonts/ and installed fonts.
- Images: ImageCache decodes and tints each file once, shared by all
  layouts, decodes in parallel, trims idle images to 128 MB. Opaque images
  wrap as rectangles; transparent PNGs follow their outline.
- Trait rows: `Rendering/TraitRow` owns them, from the parser's line to
  the badges, copy text and squeezing. End caps are part of the first/last
  badge; rows slightly too long are squeezed (block user data, so no
  relayout; Theme calls fit() in reflow/finishLayout).
- ThreadSanitizer reports through Qt's thread pool/mutexes are false
  positives (Qt isn't instrumented); prefer std::mutex in new code.

## Testing approach

- `tools/check.sh` builds build/ and runs ctest only when the build
  succeeded, so tests never run stale programs; each error, warning and
  failure is printed once. Exit 0 passed, 1 build or test failure, 2
  passed with warnings (compiler, or unrecorded drift from pf2monster's
  copy). Use it after every change. `tools/buildHook.sh`
  runs it after each edit to this project's C++/CMake files (a Claude Code
  hook in .claude/settings.json, about 25 s); `tools/preCommit.sh` is the
  git pre-commit hook (linked from .git/hooks/pre-commit).
- `tests/` holds the automated tests, built with `-DSCRIBE_BUILD_TESTS=ON`
  and run with `ctest --test-dir build` (offscreen, scratch HOME and
  XDG_CONFIG_HOME). `tests/VimTests/`: VimEngineTests (the cases in
  engine_cases.txt, whose expected results come from real Vim via
  check_with_vim.py, plus key-press tests) and VimEditorTests (the editor's
  right-click and Edit menus in Vim mode). A fifth column in
  engine_cases.txt marks a known gap (an expected failure). Add a case
  there, with check_with_vim.py --update, whenever Vim mode changes.
  `tests/RenderTests/`: renders samples/showcase.md in every theme (with and
  without compact spacing) and checks what holds on any machine: no blank
  pages, every paragraph's last word on a page, every contents entry placed,
  every image found (showcase-drake.png loaded, none drawn as a placeholder;
  PageLayout::images()/missingImages()), identical pixels when built twice.
  Also in tests/RenderTests/: TraitRowTests (badges squeezed before a row
  wraps; wraps between whole badges; badge colours; end caps),
  BoxStyleTests (box colours, sample vs note headings), RenderSchedulerTests
  (when builds start and show, stale renders dropped, cancelling, layouts
  keeping the thread alive; fake build jobs behind a gate) and ContentsTests
  (contents entries at their headings, PDF outline and pdfmark output), on
  documents written in the test. Colour checks compare against Theme
  fields, never the function under test.
  `tests/ParserTests/`: ScribeParserTests (blocks, boxes, sections, line
  handling, contents entries).
  `tests/AppTests/`: EditMenuTests, FindBarTests, ThemesMenuTests,
  PanelTests, SettingsMigrationTests, RenderSchedulingTests (quiet swap,
  newest text wins, theme/open shown at once, closing mid-render),
  PreviewFindBarTests, ContentsPanelTests (TocPanel, clicks into the
  preview/editor, exported PDF bookmarks; QtPdf optional) (one program
  each; AppTestHelpers.h opens the main window with clean settings).
- Page hashes before/after a change: `tests/RenderHashes/compare_renders.sh
  [COMMIT]` (default HEAD) builds RenderHashes against that commit's src/
  and the working tree, hashes every page of frozen copies of samples/*.md
  in every theme, with and without compact spacing, and lists what
  differs (exit 0 when identical). Not run by ctest.
  New tests: check they can fail with `tools/mutate.py CASES TEST...`
  (cases file beside the plan in tools/improvements/; it runs in a scratch
  copy), and run them once with `tools/asan.sh TEST...` (AddressSanitizer,
  fresh HOME each run: that is how a use-after-free in ~MainWindow was
  found). No stored page images (they depend on the installed fonts).

- Offscreen harnesses (`QT_QPA_PLATFORM=offscreen`) linking `src/` (minus
  main.cpp) in a scratch folder; build each in a fresh build directory if
  automoc goes stale. Run from the project root so `./fonts` loads, and
  link Fontconfig with SCRIBE_HAVE_FONTCONFIG like the app, or layouts
  differ.
- Rendering changes: hash every page of bigTest.md (all three themes, with
  and without compact spacing), showcase.md, example.md and test.md before
  and after; freeze a copy of bigTest.md first, since the user edits it.
  Text changes: also check all text is present (pdftotext).
- Performance: median of repeat builds, time until pages show, VmRSS/VmHWM;
  log in tools/Optimizations.txt.
