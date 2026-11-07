// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Renders samples/showcase.md and checks what holds on any machine, whatever
// fonts it has (so no stored page images):
//   - it lays out and paints in every theme, with and without compact
//     spacing, and no page comes out blank;
//   - no text goes missing: the last word of every paragraph is in the
//     laid-out pages (Qt's lazy layout once silently dropped the ends of
//     long blocks);
//   - every table-of-contents entry has a place on a page;
//   - every image is found (the drake, samples/showcase-drake.png, is part
//     of the repository), none drawn as a "missing image" placeholder;
//   - building twice gives the same pixels.

#include "Rendering/Fonts.h"
#include "Rendering/PageLayout.h"
#include "Rendering/ScribeParser.h"
#include "Rendering/Theme.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QtTest>

namespace
{
    QString showcaseText()
    {
        QFile file(QStringLiteral(SHOWCASE_FILE));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll())
                                              : QString();
    }

    std::shared_ptr<scribe::PageLayout> build(const scribe::Document &doc,
                                              const QString &themeKey, bool compact)
    {
        scribe::Theme theme = scribe::Theme::preset(themeKey);
        theme.compactSpacing = compact;
        return scribe::PageLayout::build(doc, scribe::PageSpec{}, theme,
                                         QFileInfo(QStringLiteral(SHOWCASE_FILE)).absolutePath());
    }

    QImage paint(const scribe::PageLayout &layout, int page)
    {
        const qreal scale = 1.0;
        QImage image(QSize(qRound(layout.spec().width * scale),
                           qRound(layout.spec().height * scale)),
                     QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        layout.paintPage(p, page);
        return image;
    }

    QByteArray hash(const QImage &image)
    {
        return QCryptographicHash::hash(
            QByteArrayView(reinterpret_cast<const char *>(image.constBits()),
                           image.sizeInBytes()),
            QCryptographicHash::Md5);
    }

    // The last word (three letters or more) of every paragraph the document's
    // blocks hold, as the text a reader should find on the pages.
    QStringList paragraphEnds(const scribe::Document &doc)
    {
        static const QRegularExpression marker(QStringLiteral(R"(\(\([^()]*\)\))"));
        // An image's alt text isn't drawn; a link's text is.
        static const QRegularExpression image(QStringLiteral(R"(!\[[^\]]*\]\([^)]*\))"));
        static const QRegularExpression link(QStringLiteral(R"(\[([^\]]*)\]\([^)]*\))"));
        static const QRegularExpression word(QStringLiteral(R"([A-Za-z]{3,})"));
        QStringList ends;
        for (const scribe::Section &section : doc.sections)
        {
            for (const scribe::Column &column : section.columns)
            {
                for (const scribe::Block &block : column.blocks)
                {
                    for (const QString &markdown : block.columns)
                    {
                        QString text = scribe::withoutTocTags(markdown);
                        text.remove(marker);
                        text.remove(image);
                        text.replace(link, QStringLiteral("\\1"));
                        const QStringList paragraphs = text.split(
                            QRegularExpression(QStringLiteral(R"(\n\s*\n)")));
                        for (const QString &paragraph : paragraphs)
                        {
                            QString last;
                            auto it = word.globalMatch(paragraph);
                            while (it.hasNext())
                            {
                                last = it.next().captured();
                            }
                            if (!last.isEmpty())
                            {
                                ends << last;
                            }
                        }
                    }
                }
            }
        }
        return ends;
    }
} // namespace

class RenderTests : public QObject
{
    Q_OBJECT

    scribe::Document doc;

    private slots:
    void initTestCase()
    {
        const QString text = showcaseText();
        QVERIFY2(!text.isEmpty(), SHOWCASE_FILE);
        doc = scribe::parse(text);
        QVERIFY(!doc.sections.isEmpty());
        QVERIFY(!doc.toc.isEmpty());
    }

    void showcase_data()
    {
        QTest::addColumn<QString>("theme");
        QTest::addColumn<bool>("compact");
        for (const scribe::Theme::Preset &preset : scribe::Theme::presets())
        {
            for (const bool compact : {false, true})
            {
                const QString key = QString::fromLatin1(preset.key);
                QTest::newRow(qPrintable(key + (compact ? QStringLiteral(", compact")
                                                        : QString())))
                    << key << compact;
            }
        }
    }

    void showcase()
    {
        QFETCH(QString, theme);
        QFETCH(bool, compact);
        const auto layout = build(doc, theme, compact);
        QVERIFY(layout);
        const int pages = static_cast<int>(layout->pages().size());
        QVERIFY2(pages >= 2, qPrintable(QString::number(pages)));

        // Every page has something drawn on it besides the background.
        for (int page = 0; page < pages; ++page)
        {
            const QImage image = paint(*layout, page);
            int dark = 0;
            for (int y = 0; y < image.height(); y += 2)
            {
                const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
                for (int x = 0; x < image.width(); x += 2)
                {
                    dark += qGray(line[x]) < 128 && qAlpha(line[x]) > 128;
                }
            }
            QVERIFY2(dark > 200, qPrintable(QStringLiteral("page %1 looks blank").arg(page + 1)));
        }

        // No text went missing.
        const QString onPages = layout->plainText().text.toLower();
        const QStringList ends = paragraphEnds(doc);
        QVERIFY(ends.size() > 20);
        for (const QString &end : ends)
        {
            QVERIFY2(onPages.contains(end.toLower()),
                     qPrintable(QStringLiteral("\"%1\" isn't on any page").arg(end)));
        }

        // Every image is found, the drake included.
        QVERIFY2(layout->missingImages().isEmpty(),
                 qPrintable(QStringLiteral("drawn as placeholders: ") +
                            layout->missingImages().join(QStringLiteral(", "))));
        QVERIFY2(layout->images().contains(QStringLiteral("showcase-drake.png")),
                 qPrintable(QStringLiteral("images loaded: ") +
                            layout->images().join(QStringLiteral(", "))));

        // Every contents entry is placed.
        const std::vector<scribe::TextPoint> &points = layout->tocPoints();
        QCOMPARE(static_cast<int>(points.size()), static_cast<int>(doc.toc.size()));
        for (size_t i = 0; i < points.size(); ++i)
        {
            QVERIFY2(points[i].isValid(),
                     qPrintable(QStringLiteral("contents entry \"%1\" has no place")
                                    .arg(doc.toc.at(static_cast<int>(i)).text)));
        }
    }

    void sameResultTwice()
    {
        const auto first = build(doc, QStringLiteral("remaster"), false);
        const auto second = build(doc, QStringLiteral("remaster"), false);
        QCOMPARE(second->pages().size(), first->pages().size());
        for (int page = 0; page < static_cast<int>(first->pages().size()); ++page)
        {
            QVERIFY2(hash(paint(*first, page)) == hash(paint(*second, page)),
                     qPrintable(QStringLiteral("page %1 differs").arg(page + 1)));
        }
    }
};

// Like the app: broken installed fonts are hidden before Qt starts, then the
// fonts in ./fonts are loaded.
int main(int argc, char **argv)
{
    scribe::hideBrokenInstalledFonts();
    QApplication app(argc, argv);
    scribe::loadFonts();
    RenderTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "RenderTests.moc"
