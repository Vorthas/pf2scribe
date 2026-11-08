// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Shared by the render tests: laying out a document written in the test,
// and finding where its words ended up.

#pragma once

#include "Rendering/Fonts.h"
#include "Rendering/PageLayout.h"
#include "Rendering/ScribeParser.h"
#include "Rendering/Theme.h"

#include <QDir>
#include <QImage>
#include <QPainter>
#include <QtTest>

#include <memory>
#include <vector>

namespace rendertest
{
    inline std::shared_ptr<scribe::PageLayout> layout(const QString &markdown,
                                                      const QString &theme = QStringLiteral("pathfinder"))
    {
        return scribe::PageLayout::build(scribe::parse(markdown), scribe::PageSpec{},
                                         scribe::Theme::preset(theme), QDir::currentPath());
    }

    // Where each occurrence of `word` (case-insensitive) starts, as a caret
    // rectangle on its page, in points; with the page.
    struct Spot
    {
        int page;
        QRectF rect;
    };
    inline std::vector<Spot> find(const scribe::PageLayout &l, const QString &word)
    {
        const scribe::PlainText text = l.plainText();
        std::vector<Spot> spots;
        qsizetype at = 0;
        while ((at = text.text.indexOf(word, at, Qt::CaseInsensitive)) >= 0)
        {
            const scribe::TextPoint point = text.points[static_cast<size_t>(at)];
            spots.push_back({point.page, l.caretRect(point)});
            at += word.size();
        }
        return spots;
    }

    // Page `page` painted at `scale` pixels per point.
    inline QImage paint(const scribe::PageLayout &l, int page, qreal scale)
    {
        QImage image(QSize(qRound(l.spec().width * scale), qRound(l.spec().height * scale)),
                     QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(scale, scale);
        l.paintPage(p, page);
        return image;
    }
} // namespace rendertest

// Like the app: broken installed fonts hidden before Qt starts, then ./fonts.
#define RENDER_TEST_MAIN(Class)                                                      \
    int main(int argc, char **argv)                                                 \
    {                                                                               \
        scribe::hideBrokenInstalledFonts();                                         \
        QApplication app(argc, argv);                                               \
        scribe::loadFonts();                                                        \
        Class tests;                                                                \
        return QTest::qExec(&tests, argc, argv);                                    \
    }
