// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Find in the rendered pages (PreviewFindBar over a PreviewWidget, no main
// window): the match count with the current match's page, next/previous
// with wrap-around, the options, trait badge and action icon text, a phrase
// that runs across a page break, a one-line selection as the search text,
// searching again when a new render arrives, and closing.

#include "Rendering/PageLayout.h"
#include "Rendering/ScribeParser.h"
#include "Rendering/Theme.h"
#include "Widgets/PreviewFindBar.h"
#include "Widgets/PreviewWidget.h"

#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtTest>

#include <memory>

namespace
{
    std::shared_ptr<const scribe::PageLayout> layoutOf(const QString &markdown)
    {
        return scribe::PageLayout::build(scribe::parse(markdown), scribe::PageSpec{},
                                         scribe::Theme::pathfinder());
    }

    // Three pages, "Dragon" once on each, "dragon" once more on the last.
    const QString kPages = QStringLiteral(
        "Dragon on the first page.\n=\nThe Dragon again, then "
        "words.\n=\nA last Dragon and a small dragon.\n");
} // namespace

class PreviewFindBarTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<QWidget> host;
    PreviewWidget *preview = nullptr;
    PreviewFindBar *bar = nullptr;
    QLineEdit *field = nullptr;
    QLabel *status = nullptr;

    void show(const QString &markdown)
    {
        host = std::make_unique<QWidget>();
        auto *layout = new QVBoxLayout(host.get());
        preview = new PreviewWidget;
        bar = new PreviewFindBar(preview);
        layout->addWidget(preview);
        layout->addWidget(bar);
        host->resize(900, 700);
        host->show();
        QVERIFY(QTest::qWaitForWindowExposed(host.get()));
        preview->setPageLayout(layoutOf(markdown));
        field = bar->findChild<QLineEdit *>();
        status = bar->findChild<QLabel *>();
        QVERIFY(field && status);
    }
    QToolButton *option(const char *text)
    {
        for (QToolButton *b : bar->findChildren<QToolButton *>())
        {
            if (b->text() == QString::fromUtf8(text))
            {
                return b;
            }
        }
        return nullptr;
    }
    void search(const QString &text)
    {
        if (!bar->isVisible())
        {
            bar->openFind();
        }
        field->clear();
        QTest::keyClicks(field, text);
    }

    private slots:
    void cleanup() { host.reset(); }

    void countsAndPages();
    void nextPreviousWrapAround();
    void options();
    void invalidAndNoResults();
    void badgesAndIcons();
    void phraseAcrossAPageBreak();
    void oneLineSelectionBecomesTheSearch();
    void newRenderIsSearchedAgain();
    void escapeCloses();
};

void PreviewFindBarTests::countsAndPages()
{
    show(kPages);
    QVERIFY(!bar->isVisible());
    search(QStringLiteral("dragon"));
    QVERIFY(bar->isVisible());
    QCOMPARE(status->text(), QStringLiteral("1 of 4, page 1"));
    QCOMPARE(preview->firstVisiblePage(), 0);
}

void PreviewFindBarTests::nextPreviousWrapAround()
{
    show(kPages);
    search(QStringLiteral("dragon"));
    QTest::keyClick(field, Qt::Key_Return);
    QCOMPARE(status->text(), QStringLiteral("2 of 4, page 2"));
    // Scrolled to it: the match is centred, so page 1's end may still show.
    QVERIFY(preview->verticalScrollBar()->value() > 0);
    QVERIFY(preview->firstVisiblePage() <= 1);
    bar->findNext();
    bar->findNext();
    QCOMPARE(status->text(), QStringLiteral("4 of 4, page 3"));
    bar->findNext(); // wraps
    QCOMPARE(status->text(), QStringLiteral("1 of 4, page 1"));
    QTest::keyClick(field, Qt::Key_Return, Qt::ShiftModifier); // back, wrapping
    QCOMPARE(status->text(), QStringLiteral("4 of 4, page 3"));
}

void PreviewFindBarTests::options()
{
    show(kPages + QStringLiteral("\nDragonfly and dragons.\n"));
    search(QStringLiteral("dragon"));
    QCOMPARE(status->text(), QStringLiteral("1 of 6, page 1"));
    option("Aa")->click();
    QVERIFY(status->text().endsWith(QStringLiteral("of 2, page 3")));
    option("Aa")->click();
    option("W")->click();
    QCOMPARE(status->text(), QStringLiteral("1 of 4, page 1"));
    option("W")->click();
    option(".*")->click();
    search(QStringLiteral("drag.n"));
    QCOMPARE(status->text(), QStringLiteral("1 of 6, page 1"));
}

void PreviewFindBarTests::invalidAndNoResults()
{
    show(kPages);
    search(QStringLiteral("griffon"));
    QCOMPARE(status->text(), QStringLiteral("No results"));
    QVERIFY(field->styleSheet().contains(QStringLiteral("#d03030")));
    option(".*")->click();
    search(QStringLiteral("dra(gon"));
    QCOMPARE(status->text(), QStringLiteral("Invalid pattern"));
    search(QString());
    QCOMPARE(status->text(), QString());
    QVERIFY(field->styleSheet().isEmpty());
}

void PreviewFindBarTests::badgesAndIcons()
{
    show(QStringLiteral("item (\n# Wyvern\n## Creature 5\n-\n;Uncommon,Large,Dragon\n"
                        "**Tail** :a: strike\n)\n"));
    search(QStringLiteral("uncommon"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1, page 1"));
    // Icons are searched as their tokens, whether or not the icon font is
    // installed.
    search(QStringLiteral(":a:"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1, page 1"));
}

void PreviewFindBarTests::phraseAcrossAPageBreak()
{
    // A paragraph long enough to run onto the next page.
    QString words;
    for (int i = 0; i < 1500; ++i)
    {
        words += QStringLiteral("w%1 ").arg(i);
    }
    show(words);
    // The two words either side of the page break.
    const scribe::PlainText text = preview->pageLayout()->plainText();
    QVERIFY(preview->pageLayout()->pages().size() >= 2);
    qsizetype breakAt = -1;
    for (size_t i = 1; i < text.points.size(); ++i)
    {
        if (text.points[i].page != text.points[i - 1].page)
        {
            breakAt = static_cast<qsizetype>(i);
            break;
        }
    }
    QVERIFY(breakAt > 0);
    const qsizetype before = text.text.lastIndexOf(QLatin1Char('w'), breakAt - 1);
    const qsizetype after = text.text.indexOf(QLatin1Char(' '), breakAt + 1);
    const QString phrase = text.text.mid(before, after - before).simplified();
    QVERIFY2(phrase.count(QLatin1Char(' ')) == 1, qPrintable(phrase));
    search(phrase);
    QVERIFY2(status->text().startsWith(QStringLiteral("1 of 1, page ")), qPrintable(status->text()));
}

void PreviewFindBarTests::oneLineSelectionBecomesTheSearch()
{
    show(QStringLiteral("Basilisk"));
    preview->selectAll();
    bar->openFind();
    QCOMPARE(field->text(), QStringLiteral("Basilisk"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1, page 1"));
    bar->closeBar();
    // Over several lines it isn't used.
    show(QStringLiteral("One\n\nTwo"));
    preview->selectAll();
    bar->openFind();
    QCOMPARE(field->text(), QString());
}

void PreviewFindBarTests::newRenderIsSearchedAgain()
{
    show(kPages);
    search(QStringLiteral("dragon"));
    bar->findNext();
    QCOMPARE(status->text(), QStringLiteral("2 of 4, page 2"));
    // An edit adds a match before the current one: still on the same one.
    preview->setPageLayout(layoutOf(QStringLiteral("dragon\n\n") + kPages));
    QCOMPARE(status->text(), QStringLiteral("3 of 5, page 2"));
    // The current one goes away: the next one after it.
    preview->setPageLayout(layoutOf(QStringLiteral("Only one dragon here.")));
    QCOMPARE(status->text(), QStringLiteral("1 of 1, page 1"));
}

void PreviewFindBarTests::escapeCloses()
{
    show(kPages);
    search(QStringLiteral("dragon"));
    QTest::keyClick(field, Qt::Key_Escape);
    QVERIFY(!bar->isVisible());
    // F3 / Find Next with the bar closed opens it, with the last search.
    bar->findNext();
    QVERIFY(bar->isVisible());
    QCOMPARE(field->text(), QStringLiteral("dragon"));
}

QTEST_MAIN(PreviewFindBarTests)
#include "PreviewFindBarTests.moc"
