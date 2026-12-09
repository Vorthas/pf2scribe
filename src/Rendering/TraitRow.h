// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#pragma once

#include <QString>
#include <QStringList>

class QTextBlock;
class QTextDocument;
class QTextFormat;

namespace scribe
{
    struct Theme;

    // An item's traits ("UNCOMMON", "MEDIUM", "DRAGON", ...) as a row of
    // filled badges, as the site draws them (".pf-trait"). The parser
    // writes a trait line; build() turns it into badges, the first and last
    // of which carry the row's end caps, so a cap never wraps onto a line
    // alone. A row a little too long for its line is squeezed (fit());
    // a longer one wraps between whole badges.
    class TraitRow
    {
        public:
        // The parser's line for an item's traits, a paragraph of its own.
        static QString line(const QStringList &names);

        // Every trait line in `doc` becomes a row of badges in `theme`'s
        // font and colours. Before the document is laid out.
        static void build(QTextDocument &doc, const Theme &theme);
        // A row made by build().
        static bool isRow(const QTextBlock &block);
        // A badge's height, in points: the row's line height.
        static qreal height();
        // Fits `row` to a line `width` layout units wide: a row that is
        // slightly too long has the space beside each badge's text narrowed
        // (by up to half), one that fits gets its badges back as made.
        // Whether the badges changed size; they take effect at the row's
        // next layout, which doesn't need the document laid out again.
        static bool fit(QTextBlock row, qreal width);

        // A badge's character format, and the trait it shows (in capitals)
        // for copied and searched text; empty for other formats.
        static bool isBadge(const QTextFormat &format);
        static QString word(const QTextFormat &format);
    };
} // namespace scribe
