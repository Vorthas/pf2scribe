// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#pragma once

#include "Rendering/PageLayout.h"

#include <QImage>
#include <QPageSize>
#include <QString>

#include <functional>

namespace scribe
{
    // The page size of `spec` as the PDF writer stores it (whole points).
    QPageSize pdfPageSize(const PageSpec &spec);

    // Writes every page of `layout` to a PDF at `path`, text as text (one
    // unit is one point), with `title` (if any) and the running app's
    // display name as its creator; `pageDone` is told after each page.
    // False if the file can't be written.
    //
    // Call it on the thread that built `layout`: the PDF writer reads font
    // data once painting is over, outside any paintPage(), which a layout
    // built on another thread doesn't allow (see textEngineMutex()). So an
    // export lays the document out again on its own thread first.
    bool writePdf(const PageLayout &layout, const QString &path, const QString &title,
                  const std::function<void(int done, int total)> &pageDone = {});

    // Page `page` of `layout` as an image at `dpi`: white, with the page
    // painted over it (its theme's paper, if any, included).
    QImage renderPage(const PageLayout &layout, int page, qreal dpi);
} // namespace scribe
