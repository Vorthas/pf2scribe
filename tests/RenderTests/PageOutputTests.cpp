// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Writing a layout's pages (Rendering/PageOutput): every page to a PDF at the
// layout's page size, with the title and the app as creator, the progress
// told page by page; a page as an image at a resolution, white under the
// page's own paper. The PDF
// is read back with pdfinfo / pdftotext when they're installed. Copied from
// pf2scribe, like the code it tests (or the other way round): the same file
// in both projects.

#include "RenderTestHelpers.h"

#include "Rendering/PageOutput.h"

#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtMath>

#include <utility>
#include <vector>

namespace
{
    // `tool`'s output for `pdf`, or a null string without the tool.
    QString poppler(const QString &tool, const QString &pdf)
    {
        if (QStandardPaths::findExecutable(tool).isEmpty())
        {
            return QString();
        }
        QProcess process;
        QStringList args{pdf};
        if (tool == QLatin1String("pdftotext"))
        {
            args << QStringLiteral("-");
        }
        process.start(tool, args);
        process.waitForFinished(30000);
        return QString::fromUtf8(process.readAllStandardOutput());
    }

    QString infoField(const QString &info, const QString &field)
    {
        const QRegularExpression line(QStringLiteral("^%1:[ \\t]*(.*)$").arg(field), QRegularExpression::MultilineOption);
        const auto m = line.match(info);
        return m.hasMatch() ? m.captured(1).trimmed() : QString();
    }

    // A document long enough for several pages.
    QString longDocument()
    {
        QString markdown = QStringLiteral("# First Heading\n\n");
        for (int i = 0; i < 120; ++i)
        {
            markdown += QStringLiteral("Paragraph %1 with enough words in it to fill a few lines of a column "
                                       "on the page, so the document runs over several pages.\n\n")
                            .arg(i);
        }
        return markdown + QStringLiteral("# Last Heading\n");
    }
} // namespace

class PageOutputTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> folder;
    QString file(const QString &name) const { return QDir(folder->path()).filePath(name); }

private slots:
    void initTestCase()
    {
        QGuiApplication::setApplicationDisplayName(QStringLiteral("Page Output Test App"));
        scribe::loadFonts();
    }
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        QVERIFY(folder->isValid());
    }

    void pdfHasEveryPageAtTheLayoutsSize();
    void pdfTitleAndCreator();
    void pdfWithoutTitle();
    void pdfTellsEachPage();
    void pdfUnwritable();
    void pageImage();
};

void PageOutputTests::pdfHasEveryPageAtTheLayoutsSize()
{
    const auto layout = rendertest::layout(longDocument());
    QVERIFY(layout->pages().size() > 1);
    const QString pdf = file(QStringLiteral("long.pdf"));
    QVERIFY(scribe::writePdf(*layout, pdf, QStringLiteral("Long")));
    const QString info = poppler(QStringLiteral("pdfinfo"), pdf);
    if (info.isNull())
    {
        QSKIP("pdfinfo isn't installed");
    }
    QCOMPARE(infoField(info, QStringLiteral("Pages")).toInt(), static_cast<int>(layout->pages().size()));
    // "595 x 842 pts (A4)": the size pdfPageSize() gives, which is the
    // layout's page in whole points, matched to a standard size when one is
    // close (QPageSize: Scribe's 595.28 x 840.47 becomes A4, 595 x 842).
    const QSizeF size(layout->spec().width, layout->spec().height);
    static const QRegularExpression pts(QStringLiteral(R"(^([\d.]+) x ([\d.]+) pts)"));
    const auto m = pts.match(infoField(info, QStringLiteral("Page size")));
    QVERIFY(m.hasMatch());
    QVERIFY(qAbs(m.captured(1).toDouble() - size.width()) < 2);
    QVERIFY(qAbs(m.captured(2).toDouble() - size.height()) < 2);
    QCOMPARE(scribe::pdfPageSize(layout->spec()).sizePoints(), QSizeF(m.captured(1).toDouble(), m.captured(2).toDouble()));
    const QString text = poppler(QStringLiteral("pdftotext"), pdf);
    QVERIFY(text.contains(QStringLiteral("First Heading"), Qt::CaseInsensitive));
    QVERIFY(text.contains(QStringLiteral("Last Heading"), Qt::CaseInsensitive));
}

void PageOutputTests::pdfTitleAndCreator()
{
    const auto layout = rendertest::layout(QStringLiteral("# Short\n\nOne paragraph.\n"));
    const QString pdf = file(QStringLiteral("short.pdf"));
    QVERIFY(scribe::writePdf(*layout, pdf, QStringLiteral("Lantern Imp")));
    const QString info = poppler(QStringLiteral("pdfinfo"), pdf);
    if (info.isNull())
    {
        QSKIP("pdfinfo isn't installed");
    }
    QCOMPARE(infoField(info, QStringLiteral("Title")), QStringLiteral("Lantern Imp"));
    QCOMPARE(infoField(info, QStringLiteral("Creator")), QStringLiteral("Page Output Test App"));
}

void PageOutputTests::pdfWithoutTitle()
{
    const auto layout = rendertest::layout(QStringLiteral("One paragraph.\n"));
    const QString pdf = file(QStringLiteral("untitled.pdf"));
    QVERIFY(scribe::writePdf(*layout, pdf, QString()));
    const QString info = poppler(QStringLiteral("pdfinfo"), pdf);
    if (info.isNull())
    {
        QSKIP("pdfinfo isn't installed");
    }
    QCOMPARE(infoField(info, QStringLiteral("Title")), QString());
}

void PageOutputTests::pdfTellsEachPage()
{
    const auto layout = rendertest::layout(longDocument());
    const int count = static_cast<int>(layout->pages().size());
    std::vector<std::pair<int, int>> told;
    QVERIFY(scribe::writePdf(*layout, file(QStringLiteral("told.pdf")), QString(),
                             [&](int done, int total) { told.emplace_back(done, total); }));
    QCOMPARE(static_cast<int>(told.size()), count);
    for (int i = 0; i < count; ++i)
    {
        QCOMPARE(told[static_cast<size_t>(i)], std::make_pair(i + 1, count));
    }
}

void PageOutputTests::pdfUnwritable()
{
    const auto layout = rendertest::layout(QStringLiteral("One paragraph.\n"));
    QVERIFY(!scribe::writePdf(*layout, file(QStringLiteral("no/such/folder/x.pdf")), QString()));
}

void PageOutputTests::pageImage()
{
    const auto layout = rendertest::layout(QStringLiteral("# Short\n\nOne paragraph.\n"));
    const QImage image = scribe::renderPage(*layout, 0, 150);
    QCOMPARE(image.width(), qCeil(layout->spec().width * 150 / 72.0));
    QCOMPARE(image.height(), qCeil(layout->spec().height * 150 / 72.0));
    QCOMPARE(image.dotsPerMeterX(), qRound(150 / 0.0254));
    QCOMPARE(image.dotsPerMeterY(), qRound(150 / 0.0254));
    // The theme's paper in a corner; something drawn.
    QCOMPARE(image.pixelColor(0, 0), scribe::Theme::preset(QStringLiteral("pathfinder")).pageBg);
    bool inked = false;
    for (int y = 0; y < image.height() && !inked; y += 2)
    {
        for (int x = 0; x < image.width() && !inked; x += 2)
        {
            inked = image.pixelColor(x, y).lightness() < 128;
        }
    }
    QVERIFY(inked);

    // White under a page with no paper of its own.
    scribe::Theme clear = scribe::Theme::preset(QStringLiteral("pathfinder"));
    clear.pageBg = Qt::transparent;
    const auto bare = scribe::PageLayout::build(scribe::parse(QStringLiteral("One paragraph.\n")),
                                                scribe::PageSpec{}, clear, QDir::currentPath());
    QCOMPARE(scribe::renderPage(*bare, 0, 72).pixelColor(0, 0), QColor(Qt::white));
}

QTEST_MAIN(PageOutputTests)
#include "PageOutputTests.moc"
