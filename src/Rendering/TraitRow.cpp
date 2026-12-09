// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#include "Rendering/TraitRow.h"

#include "Rendering/Theme.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QObject>
#include <QPainter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextObjectInterface>

namespace scribe
{
    namespace
    {
        // Starts the parser's trait line. A private-use character, so it
        // can't clash with document text.
        constexpr char16_t kMarker = u'';

        // Block property: a row made by build().
        constexpr int kRowProperty = QTextFormat::UserProperty + 3;

        // A badge is an inline object; its text, font, colours and sizes
        // travel in its QTextCharFormat, so one handler serves every
        // document.
        constexpr int kObjectType = QTextFormat::UserObject + 1;
        enum Property
        {
            Text = QTextFormat::UserProperty + 20,
            Fill,
            Border,
            TextColor,
            PadTop,
            PadBottom,
            PadX,
            BorderY,
            BorderX,
            FontSize,
            CapWidth,
            CapLeft,
            CapRight
        };

        // Sizes, in points (".pf-trait" and ".pf-trait-edge" in the site's
        // stylesheet).
        struct Metrics
        {
            qreal padTop = 0.25 * kRem;
            qreal padBottom = 0.1 * kRem;
            qreal padX = 0.5 * kRem;
            qreal borderY = 0.15 * kRem;
            qreal borderX = 0.1 * kRem;
            qreal fontSize = 0.8 * kRem;
            qreal capWidth = 2.25; // 3px

            qreal height() const
            {
                return 2 * borderY + padTop + fontSize + padBottom;
            }
        };

        // A row's narrower space beside the text (see fit()). Block user
        // data, because changing it must not make Qt lay the document out
        // again: Theme::reflow() fits rows on a laid-out page.
        struct RowPadX : QTextBlockUserData
        {
            qreal padX = 0;
        };

        // Layout units per point of the document's paint device.
        qreal unitsPerPoint(const QTextDocument *doc)
        {
            const QPaintDevice *device = doc->documentLayout()->paintDevice();
            return device ? device->logicalDpiY() / 72.0 : 1.0;
        }

        Metrics metricsOf(const QTextFormat &f)
        {
            Metrics m;
            m.padTop = f.doubleProperty(PadTop);
            m.padBottom = f.doubleProperty(PadBottom);
            m.padX = f.doubleProperty(PadX);
            m.borderY = f.doubleProperty(BorderY);
            m.borderX = f.doubleProperty(BorderX);
            m.fontSize = f.doubleProperty(FontSize);
            m.capWidth = f.doubleProperty(CapWidth);
            return m;
        }

        // Width of the caps a badge carries, in points.
        qreal capsWidth(const QTextFormat &f, const Metrics &m)
        {
            return m.capWidth * ((f.boolProperty(CapLeft) ? 1 : 0) +
                                 (f.boolProperty(CapRight) ? 1 : 0));
        }

        // A badge's width in layout units, with `padX` either side of its
        // text.
        qreal widthWith(const QTextDocument *doc, const QTextFormat &format,
                        qreal padX)
        {
            const Metrics m = metricsOf(format);
            const QFontMetricsF metrics(format.toCharFormat().font(),
                                        doc->documentLayout()->paintDevice());
            return metrics.horizontalAdvance(format.stringProperty(Text)) +
                   (2 * (padX + m.borderX) + capsWidth(format, m)) *
                       unitsPerPoint(doc);
        }

        // Format for one badge; end caps in `border` colour on the sides
        // asked for.
        QTextCharFormat badgeFormat(const QString &text, const QFont &font,
                                    const QColor &fill, const QColor &border,
                                    const QColor &textColor,
                                    const Metrics &metrics, bool capLeft,
                                    bool capRight)
        {
            QTextCharFormat f;
            f.setObjectType(kObjectType);
            f.setFont(font);
            f.setProperty(Text, text);
            f.setProperty(Fill, fill);
            f.setProperty(Border, border);
            f.setProperty(TextColor, textColor);
            f.setProperty(PadTop, metrics.padTop);
            f.setProperty(PadBottom, metrics.padBottom);
            f.setProperty(PadX, metrics.padX);
            f.setProperty(BorderY, metrics.borderY);
            f.setProperty(BorderX, metrics.borderX);
            f.setProperty(FontSize, metrics.fontSize);
            f.setProperty(CapWidth, metrics.capWidth);
            f.setProperty(CapLeft, capLeft);
            f.setProperty(CapRight, capRight);
            return f;
        }
    } // namespace

    // Sizes and draws the badges.
    class TraitBadgeHandler : public QObject, public QTextObjectInterface
    {
        Q_OBJECT
        Q_INTERFACES(QTextObjectInterface)

        public:
        QSizeF intrinsicSize(QTextDocument *doc, int posInDocument,
                             const QTextFormat &format) override
        {
            qreal padX = metricsOf(format).padX;
            if (const auto *row = dynamic_cast<const RowPadX *>(
                    doc->findBlock(posInDocument).userData()))
            {
                padX = row->padX;
            }
            return QSizeF(widthWith(doc, format, padX),
                          metricsOf(format).height() * unitsPerPoint(doc));
        }

        void drawObject(QPainter *painter, const QRectF &rect, QTextDocument *doc,
                        int, const QTextFormat &format) override
        {
            const qreal units = unitsPerPoint(doc);
            const Metrics m = metricsOf(format);
            const QString text = format.stringProperty(Text);
            const QColor border = format.colorProperty(Border);

            painter->save();
            painter->setPen(Qt::NoPen);

            // The caps, then the border as a frame around the fill, like a
            // CSS border. Both are in the border colour, so one fill does.
            painter->fillRect(rect, border);
            const qreal cap = m.capWidth * units;
            const QRectF badge =
                rect.adjusted(format.boolProperty(CapLeft) ? cap : 0, 0,
                              format.boolProperty(CapRight) ? -cap : 0, 0);
            const QRectF inner =
                badge.adjusted(m.borderX * units, m.borderY * units,
                               -m.borderX * units, -m.borderY * units);
            painter->fillRect(inner, format.colorProperty(Fill));

            // The text goes through a QTextLayout on the document's own
            // paint device, like the document's text, so it comes out the
            // same on screen and in a PDF. "line-height: 1", centred on the
            // content box.
            const QFont font = format.toCharFormat().font();
            QTextLayout layout(text, font, doc->documentLayout()->paintDevice());
            layout.beginLayout();
            QTextLine line = layout.createLine();
            layout.endLayout();
            const qreal contentTop = inner.top() + m.padTop * units;
            const qreal lineBox = m.fontSize * units;
            const qreal y =
                contentTop + (lineBox - line.ascent() - line.descent()) / 2;
            const qreal x =
                inner.left() + (inner.width() - line.naturalTextWidth()) / 2;
            painter->setPen(format.colorProperty(TextColor));
            layout.draw(painter, QPointF(x, y));
            painter->restore();
        }
    };

    QString TraitRow::line(const QStringList &names)
    {
        return QChar(kMarker) + names.join(QLatin1Char(','));
    }

    void TraitRow::build(QTextDocument &doc, const Theme &theme)
    {
        static TraitBadgeHandler handler;
        doc.documentLayout()->registerHandler(kObjectType, &handler);

        const auto [size, weight] =
            theme.fitFont(theme.goodCondensedFamilies, 0.8 * kRem, true);
        QTextCharFormat fontFormat;
        fontFormat.setFontFamilies(theme.goodCondensedFamilies);
        fontFormat.setFontPointSize(size);
        fontFormat.setFontWeight(weight);
        const QFont font = fontFormat.font();
        const Metrics metrics;
        const QString object(QChar::ObjectReplacementCharacter);

        for (QTextBlock b = doc.begin(); b.isValid(); b = b.next())
        {
            const QString text = b.text();
            if (!text.startsWith(QChar(kMarker)))
            {
                continue;
            }
            QTextCursor row(b);
            row.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            row.removeSelectedText();

            const QStringList names =
                text.mid(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (int i = 0; i < names.size(); ++i)
            {
                // The row's end caps go on its first and last badges.
                row.insertText(object,
                               badgeFormat(names[i].toUpper(), font,
                                           theme.traitColor(names[i]),
                                           theme.traitBorder, Qt::white, metrics,
                                           i == 0, i == names.size() - 1));
            }

            QTextBlockFormat mark;
            mark.setProperty(kRowProperty, true);
            row.mergeBlockFormat(mark);
        }
    }

    bool TraitRow::isRow(const QTextBlock &block)
    {
        return block.blockFormat().boolProperty(kRowProperty);
    }

    qreal TraitRow::height()
    {
        return Metrics{}.height();
    }

    bool TraitRow::fit(QTextBlock row, qreal width)
    {
        const QTextDocument *doc = row.document();
        qreal needed = 0;
        int badges = 0;
        qreal padX = 0;
        for (auto it = row.begin(); !it.atEnd(); ++it)
        {
            const QTextFragment fragment = it.fragment();
            const QTextCharFormat format = fragment.charFormat();
            if (format.objectType() != kObjectType)
            {
                continue;
            }
            needed += fragment.length() * widthWith(doc, format, format.doubleProperty(PadX));
            badges += fragment.length();
            padX = format.doubleProperty(PadX);
        }
        qreal fitted = -1; // as made
        if (badges > 0 && needed > width)
        {
            // Each badge gives up this much on either side, in points, with
            // a little to spare against rounding.
            const qreal cut = (needed - width) / unitsPerPoint(doc) / (2.0 * badges) + 0.05;
            if (cut <= padX / 2)
            {
                fitted = padX - cut;
            }
        }
        if (fitted < 0)
        {
            if (!row.userData())
            {
                return false;
            }
            row.setUserData(nullptr);
            return true;
        }
        auto *data = new RowPadX;
        data->padX = fitted;
        row.setUserData(data);
        return true;
    }

    bool TraitRow::isBadge(const QTextFormat &format)
    {
        return format.objectType() == kObjectType;
    }

    QString TraitRow::word(const QTextFormat &format)
    {
        return isBadge(format) ? format.stringProperty(Text) : QString();
    }
} // namespace scribe

#include "TraitRow.moc"
