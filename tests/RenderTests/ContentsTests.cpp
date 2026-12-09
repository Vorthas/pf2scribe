// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The table of contents below the window: where PageLayout places each
// ((...)) entry (contents()), and the PDF bookmarks made from them
// (addPdfOutline into a written PDF, pdfmarkOutline for Ghostscript).
// With QtPdf installed, the bookmarks are also read back by Qt's own PDF
// reader; without it, only from the file's text.

#include "RenderTestHelpers.h"

#include "Rendering/PdfOutline.h"

#include <QApplication>
#include <QFile>
#include <QPageSize>
#include <QPdfWriter>
#include <QTemporaryDir>

#ifdef SCRIBE_TEST_HAVE_QTPDF
#include <QPdfBookmarkModel>
#include <QPdfDocument>
#endif

using namespace scribe;

namespace
{
    // Headings in body text, in a box, in a sidebar and in a stat block,
    // over two pages, nested by "+".
    const QString kDocument = QStringLiteral(
        "# Opening ((Opening))\n"
        "Some text on the first page.\n"
        "\n"
        "## Details ((+Details))\n"
        "More text.\n"
        "\n"
        "info (\n"
        "## Boxed ((++Boxed))\n"
        "Inside a box.\n"
        ")\n"
        "=\n"
        "right (\n"
        "# Aside ((+Aside))\n"
        "A sidebar.\n"
        ")\n"
        "# Second Page ((Second Page))\n"
        "Text beside the sidebar.\n"
        "/\n"
        "item (\n"
        "# Goblin ((+Goblin))\n"
        "## Creature 1\n"
        "-\n"
        "**Perception** +2\n"
        ")\n");

    // The laid-out text starting at `point`. A line break carries the
    // position of the line after it, so it's skipped.
    QString textAt(const PageLayout &layout, const TextPoint &point, int length)
    {
        const PlainText text = layout.plainText();
        for (size_t i = 0; i < text.points.size(); ++i)
        {
            const TextPoint &p = text.points[i];
            if (p.page == point.page && p.item == point.item && p.pos == point.pos &&
                text.text.at(static_cast<qsizetype>(i)) != QLatin1Char('\n'))
            {
                return text.text.mid(static_cast<qsizetype>(i), length);
            }
        }
        return {};
    }

    // A PDF of `pages` A4 pages, as QPdfWriter writes one for an export.
    bool writePdf(const QString &path, int pages)
    {
        QPdfWriter writer(path);
        writer.setResolution(72);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageMargins(QMarginsF(0, 0, 0, 0));
        QPainter painter(&writer);
        for (int i = 0; i < pages; ++i)
        {
            if (i > 0)
            {
                writer.newPage();
            }
            painter.drawText(QPointF(72, 72), QStringLiteral("Page %1").arg(i + 1));
        }
        return painter.end();
    }

    QByteArray readAll(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    // The bookmarks used for the PDF tests: two roots, the first with two
    // children, one of which has no known place.
    std::vector<OutlineEntry> outline()
    {
        return {{QStringLiteral("Alpha"), 0, 0, 100},
                {QStringLiteral("Alpha One"), 1, 1, 50},
                {QStringLiteral("Alpha Two"), 1, -1, 0},
                {QStringLiteral("Beta é"), 0, 2, 10}};
    }

    QByteArray hexTitle(const QString &title)
    {
        QByteArray hex = "<FEFF";
        for (const QChar c : title)
        {
            hex += QByteArray::number(c.unicode() + 0x10000, 16).mid(1).toUpper();
        }
        return hex + '>';
    }
} // namespace

class ContentsTests : public QObject
{
    Q_OBJECT

    private slots:
    void everyEntryIsPlacedAtItsHeading();
    void entriesInDocumentOrder();
    void unplacedWithoutAHeading();
    void outlineIsAppendedToThePdf();
    void outlineTreeAndPlaces();
    void outlineLeavesABadFileAlone();
    void noEntriesNoChange();
    void pdfmarkLines();
};

void ContentsTests::everyEntryIsPlacedAtItsHeading()
{
    const auto layout = PageLayout::build(parse(kDocument), PageSpec{}, Theme::pathfinder());
    const std::vector<ContentsEntry> &contents = layout->contents();
    QCOMPARE(static_cast<int>(contents.size()), 6);
    const char *titles[] = {"Opening", "Details", "Boxed", "Aside", "Second Page", "Goblin"};
    const int levels[] = {0, 1, 2, 1, 0, 1};
    const int lines[] = {0, 3, 7, 12, 15, 19};
    const int pages[] = {0, 0, 0, 1, 1, 1};
    for (size_t i = 0; i < contents.size(); ++i)
    {
        const ContentsEntry &entry = contents[i];
        QCOMPARE(entry.text, QString::fromLatin1(titles[i]));
        QCOMPARE(entry.level, levels[i]);
        QCOMPARE(entry.line, lines[i]);
        QVERIFY2(entry.point.isValid(), qPrintable(entry.text));
        QCOMPARE(entry.point.page, pages[i]);
        // The point is the start of the heading's text (headings in stat
        // blocks and Taroca headings may be capitalised).
        QCOMPARE(textAt(*layout, entry.point, static_cast<int>(entry.text.size())).toLower(),
                 entry.text.toLower());
        QVERIFY(layout->caretRect(entry.point).height() > 0);
    }
}

void ContentsTests::entriesInDocumentOrder()
{
    const auto layout =
        PageLayout::build(parse(kDocument), PageSpec{}, Theme::pathfinder());
    const auto at = [&](size_t i) { return layout->caretRect(layout->contents().at(i).point); };
    // On the first page the headings run down the page.
    QVERIFY(at(0).top() < at(1).top());
    QVERIFY(at(1).top() < at(2).top());
    // The sidebar's heading and the text's are side by side.
    QVERIFY(at(3).left() > at(4).left());
}

void ContentsTests::unplacedWithoutAHeading()
{
    // A marker on a line that isn't a heading is plain text: no entry. One
    // whose heading has no text still gets an entry (named by the marker),
    // but the empty heading isn't drawn: the entry points at the next one.
    const Document doc = parse(QStringLiteral("Text ((Not an entry))\n\n# ((Empty))\n\n# Real ((Real))"));
    QCOMPARE(doc.toc.size(), 2);
    QCOMPARE(doc.toc[0].text, QStringLiteral("Empty"));
    const auto layout = PageLayout::build(doc, PageSpec{}, Theme::pathfinder());
    const std::vector<ContentsEntry> &contents = layout->contents();
    QCOMPARE(static_cast<int>(contents.size()), 2);
    QCOMPARE(contents[0].text, QStringLiteral("Empty"));
    const TextPoint &empty = contents[0].point;
    const TextPoint &real = contents[1].point;
    QVERIFY(real.isValid());
    QCOMPARE(textAt(*layout, real, 4), QStringLiteral("Real"));
    QCOMPARE(empty.page, real.page);
    QCOMPARE(empty.pos, real.pos);
}

void ContentsTests::outlineIsAppendedToThePdf()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(writePdf(path, 3));
    const QByteArray before = readAll(path);
    QString error;
    QVERIFY2(addPdfOutline(path, outline(), &error), qPrintable(error));
    const QByteArray after = readAll(path);
    // An incremental update: everything Qt wrote stays as it was.
    QVERIFY(after.startsWith(before));
    const QByteArray added = after.mid(before.size());
    QVERIFY(added.contains("/Type /Outlines"));
    QVERIFY(added.contains("/PageMode /UseOutlines"));
    QVERIFY(added.contains("/Prev ")); // the trailer points back at Qt's
    QVERIFY(added.trimmed().endsWith("%%EOF"));
    for (const OutlineEntry &e : outline())
    {
        QVERIFY2(added.contains(hexTitle(e.title)), qPrintable(e.title));
    }
    // Two root entries; Alpha's two children closed (negative count).
    QVERIFY(added.contains("/Count 2 >>"));
    QVERIFY(added.contains("/Count -2"));
}

void ContentsTests::outlineTreeAndPlaces()
{
#ifndef SCRIBE_TEST_HAVE_QTPDF
    QSKIP("QtPdf isn't installed: bookmarks checked from the file's text only");
#else
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(writePdf(path, 3));
    QVERIFY(addPdfOutline(path, outline()));
    QPdfDocument pdf;
    QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
    QCOMPARE(pdf.pageCount(), 3);
    QPdfBookmarkModel model;
    model.setDocument(&pdf);
    QCOMPARE(model.rowCount(), 2);
    const QModelIndex alpha = model.index(0, 0);
    const QModelIndex beta = model.index(1, 0);
    auto title = [&](const QModelIndex &i) {
        return model.data(i, int(QPdfBookmarkModel::Role::Title)).toString();
    };
    auto page = [&](const QModelIndex &i) {
        return model.data(i, int(QPdfBookmarkModel::Role::Page)).toInt();
    };
    QCOMPARE(title(alpha), QStringLiteral("Alpha"));
    QCOMPARE(title(beta), QStringLiteral("Beta é"));
    QCOMPARE(model.rowCount(alpha), 2);
    QCOMPARE(title(model.index(0, 0, alpha)), QStringLiteral("Alpha One"));
    QCOMPARE(page(alpha), 0);
    QCOMPARE(page(model.index(0, 0, alpha)), 1);
    // An entry without a place takes the next known entry's.
    QCOMPARE(page(model.index(1, 0, alpha)), 2);
    QCOMPARE(page(beta), 2);
#endif
}

void ContentsTests::outlineLeavesABadFileAlone()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("not.pdf"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a PDF at all\n");
    }
    QString error;
    QVERIFY(!addPdfOutline(path, outline(), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(readAll(path), QByteArray("not a PDF at all\n"));
    QVERIFY(!addPdfOutline(dir.filePath(QStringLiteral("missing.pdf")), outline(), &error));
}

void ContentsTests::noEntriesNoChange()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(writePdf(path, 1));
    const QByteArray before = readAll(path);
    QVERIFY(addPdfOutline(path, {}));
    QCOMPARE(readAll(path), before);
}

void ContentsTests::pdfmarkLines()
{
    const QString marks = pdfmarkOutline(outline(), 800);
    const QStringList lines = marks.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 4);
    QCOMPARE(lines[0], QStringLiteral("[/Count -2 /Page 1 /View [/XYZ null 700.00 null] /Title ") +
                           QString::fromLatin1(hexTitle(QStringLiteral("Alpha"))) +
                           QStringLiteral(" /OUT pdfmark"));
    QCOMPARE(lines[1], QStringLiteral("[/Page 2 /View [/XYZ null 750.00 null] /Title ") +
                           QString::fromLatin1(hexTitle(QStringLiteral("Alpha One"))) +
                           QStringLiteral(" /OUT pdfmark"));
    // No place of its own: the next entry's (Beta, page 3, 10 pt down).
    QVERIFY(lines[2].startsWith(QStringLiteral("[/Page 3 /View [/XYZ null 790.00 null]")));
    QVERIFY(lines[3].startsWith(QStringLiteral("[/Page 3 ")));
}

RENDER_TEST_MAIN(ContentsTests)
#include "ContentsTests.moc"
