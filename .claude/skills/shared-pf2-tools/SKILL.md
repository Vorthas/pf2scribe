---
name: shared-pf2-tools
description: Rendering code shared with pf2scribe (copied into src/Rendering). Use when editing src/Rendering, the preview's build thread or anything that paints a layout, font loading, ImageCache, or when judging ThreadSanitizer/ASan reports or rendering before/after checks.
---

# Lessons from pf2scribe for the copied Rendering code

`src/Rendering/` was copied from pf2scribe (`../PF2eScribeNative/`), and these
rules came with it. Each one was learned from a real failure there.

## Font engines are per thread

Qt font engines and FreeType are per thread. A QTextDocument laid out on a
worker thread keeps that thread's font engines when it's painted on the GUI
thread. In pf2scribe this caused segfaults in FreeType (2026-10-02): the
thread pool retired the idle worker after 30 s and freed FreeType data under
the shown layout, and building while painting raced on the same engines.

- One long-lived build thread that outlives every layout.
  `Rendering/RenderScheduler` owns it (a std::thread) and every layout it
  hands out holds a reference to it, so no teardown order is needed. Both
  apps use it (pf2monster since 2026-12-08, the same files, with a quiet
  spell of 0: each build is shown when it's done).
- The build thread has no Qt event dispatcher, so Qt warns
  "QBasicTimer::start: current thread's event dispatcher has already been
  destroyed" when it can't start the lazy-layout timer (below). The timer
  isn't wanted there; RenderScheduler.cpp installs a message handler once
  that drops only that warning, only from the build thread, and passes
  everything else on. RenderSchedulerTests (longTextBuildsQuietly,
  timerWarningElsewhereStillShown) and the RenderSchedulingTests suites
  fail on that warning (QTest::failOnWarning).
- Take `textEngineMutex()` (a fair lock in PageLayout) around anything that
  reads or paints a background-built layout; PageLayout takes it per band in
  run(), in every public method and in its destructor.
- PDF export builds its layout on the GUI thread.
- After touching any of this: an ASan run that idles over 30 s and then
  scrolls and zooms, and a TSan stress test.

Full write-up: `../PF2eScribeNative/tools/Optimizations.txt`, "CRASH FIX
(2026-10-02)".

## Qt lays text out lazily

QTextDocumentLayout lays out about the first 1000 characters when a width is
set and the rest on a timer that never runs here. documentSize() and
blockBoundingRect(lastBlock) don't finish it; frameBoundingRect(rootFrame)
does. Any edit after setTextWidth, or any geometry read, needs
`doc.documentLayout()->frameBoundingRect(doc.rootFrame())` first, or the end
of long text silently disappears. Statblocks are exactly the long item()
blocks this hit.

Moving pf2scribe's tab-stop edit before that call changed the output (213
pages became 209): leave Theme::finishLayout's order alone.

## Checking rendering changes

A pixel baseline can share a bug: the lost text above passed pixel-diff tests
because the baseline was missing it too. For text changes also check all the
text is present (pdftotext: each paragraph's last words), besides comparing
image hashes (`tools/harness/statblockdump`).

## Fonts with bad metadata

FF Good Pro's files all claim regular weight, and its italics lack the
italic flag, so Qt slants them twice. `hideBrokenInstalledFonts()` (called
before QApplication) and `fixStyleMetadata()` in Fonts.cpp repair this; keep
both.

## Images

ImageCache decodes and tints each file once, shared by every layout, decodes
in parallel and trims idle images to 128 MB.

## ThreadSanitizer

Qt isn't built with TSan, so TSan reports hand-offs through Qt's own thread
pool and mutexes as races. Judge reports in this project's code only, and use
std::mutex in new code so TSan can see it.
