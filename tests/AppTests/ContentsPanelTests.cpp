// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The contents in the window. TocPanel on its own: the tree nested by "+",
// which entries are open (kept across renders), the filter, and what clicks
// and keys ask for. Then the main window with samples/showcase.md: clicking
// an entry shows its page, double-clicking goes to its line, and File >
// Export PDF and Export Bookmarks write the same entries as bookmarks; the
// PDF has the preview's pages, at the page size, with the document's title
// and its text.

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"
#include "Rendering/ScribeParser.h"
#include "Widgets/PreviewWidget.h"
#include "Widgets/TocPanel.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QPageSize>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTimer>
#include <QTreeView>

#ifdef SCRIBE_TEST_HAVE_QTPDF
#include <QPdfBookmarkModel>
#include <QPdfDocument>
#endif

using scribe::ContentsEntry;
using scribe::TextPoint;
using scribe::TocEntry;

namespace
{
    // What a panel asked for, in order: "point p.i.pos", "line n", "leave".
    struct Requests
    {
        QStringList log;
        void watch(TocPanel *panel)
        {
            QObject::connect(panel, &TocPanel::entryChosen, panel, [this](const TextPoint &p) {
                log << QStringLiteral("point %1.%2.%3").arg(p.page).arg(p.item).arg(p.pos);
            });
            QObject::connect(panel, &TocPanel::lineChosen, panel,
                             [this](int line) { log << QStringLiteral("line %1").arg(line); });
            QObject::connect(panel, &TocPanel::leaveRequested, panel,
                             [this] { log << QStringLiteral("leave"); });
        }
    };

    // Every row of the tree, depth first, as "  title" indented by depth,
    // with "+" when it has entries under it and they're shown.
    QStringList shownTree(QTreeView *view)
    {
        QStringList out;
        std::function<void(const QModelIndex &, int)> walk = [&](const QModelIndex &parent,
                                                                 int depth) {
            const QAbstractItemModel *model = view->model();
            for (int r = 0; r < model->rowCount(parent); ++r)
            {
                const QModelIndex i = model->index(r, 0, parent);
                out << QString(2 * depth, QLatin1Char(' ')) + i.data().toString() +
                           (model->hasChildren(i) && view->isExpanded(i) ? QStringLiteral(" +")
                                                                         : QString());
                walk(i, depth + 1);
            }
        };
        walk({}, 0);
        return out;
    }

    QModelIndex find(QTreeView *view, const QString &title)
    {
        const QModelIndexList found = view->model()->match(
            view->model()->index(0, 0), Qt::DisplayRole, title, 1,
            Qt::MatchExactly | Qt::MatchRecursive);
        return found.value(0);
    }

    void click(QTreeView *view, const QModelIndex &index)
    {
        view->scrollTo(index);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->visualRect(index).center());
    }

    // As a user does it: a click, then a second press that Qt reports as a
    // double-click. Waits first, so an earlier click doesn't pair with it.
    void doubleClick(QTreeView *view, const QModelIndex &index)
    {
        view->scrollTo(index);
        const QPoint at = view->visualRect(index).center();
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at);
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, at);
    }

    // Answers the next save dialog with `path`.
    void answerSaveDialog(const QString &path)
    {
        auto *poll = new QTimer;
        poll->setInterval(50);
        QObject::connect(poll, &QTimer::timeout, poll, [poll, path] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog)
            {
                return;
            }
            poll->stop();
            poll->deleteLater();
            dialog->setDirectory(QFileInfo(path).absolutePath());
            if (auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
            {
                name->setText(QFileInfo(path).fileName());
            }
            QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
        });
        poll->start();
    }

    const std::vector<ContentsEntry> kEntries{
        {0, QStringLiteral("Alpha"), 1, {0, 0, 0}},
        {1, QStringLiteral("Alpha One"), 4, {0, 1, 5}},
        {2, QStringLiteral("Deep"), 6, {1, 0, 2}},
        {0, QStringLiteral("Beta"), 9, {1, 2, 0}}};
} // namespace

class ContentsPanelTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<TocPanel> panel;
    QTreeView *view = nullptr;
    QLineEdit *filter = nullptr;

    void newPanel()
    {
        panel = std::make_unique<TocPanel>();
        panel->resize(300, 400);
        panel->show();
        QVERIFY(QTest::qWaitForWindowExposed(panel.get()));
        view = panel->findChild<QTreeView *>();
        filter = panel->findChild<QLineEdit *>();
        QVERIFY(view && filter);
        panel->setContents(kEntries);
    }

    private slots:
    void initTestCase() { apptest::useTestSettings("ContentsPanelTests"); }
    void cleanupTestCase() { QSettings().clear(); }

    void treeNestedByLevel();
    void openEntriesKeptAcrossRenders();
    void filterShowsMatchesWithTheirParents();
    void clicksAndKeys();
    void escapeInTheFilter();
    void windowClickShowsThePage();
    void windowDoubleClickGoesToTheLine();
    void exportPdfHasTheBookmarks();
    void exportPdfPagesTitleAndText();
    void exportBookmarksFile();
};

void ContentsPanelTests::treeNestedByLevel()
{
    newPanel();
    // The top level opens the first time; deeper levels start closed.
    QCOMPARE(shownTree(view), (QStringList{QStringLiteral("Alpha +"),
                                           QStringLiteral("  Alpha One"),
                                           QStringLiteral("    Deep"),
                                           QStringLiteral("Beta")}));
}

void ContentsPanelTests::openEntriesKeptAcrossRenders()
{
    newPanel();
    view->expand(find(view, QStringLiteral("Alpha One")));
    view->collapse(find(view, QStringLiteral("Alpha")));
    view->expand(find(view, QStringLiteral("Alpha")));
    panel->setContents(kEntries); // a new render of the same document
    QCOMPARE(shownTree(view), (QStringList{QStringLiteral("Alpha +"),
                                           QStringLiteral("  Alpha One +"),
                                           QStringLiteral("    Deep"),
                                           QStringLiteral("Beta")}));
    view->collapse(find(view, QStringLiteral("Alpha")));
    panel->setContents(kEntries);
    QVERIFY(!view->isExpanded(find(view, QStringLiteral("Alpha"))));
    // Another document: back to the first-time state.
    panel->forgetExpanded();
    panel->setContents(kEntries);
    QVERIFY(view->isExpanded(find(view, QStringLiteral("Alpha"))));
    QVERIFY(!view->isExpanded(find(view, QStringLiteral("Alpha One"))));
}

void ContentsPanelTests::filterShowsMatchesWithTheirParents()
{
    newPanel();
    QTest::keyClicks(filter, QStringLiteral("deep"));
    QCOMPARE(shownTree(view), (QStringList{QStringLiteral("Alpha +"),
                                           QStringLiteral("  Alpha One +"),
                                           QStringLiteral("    Deep")}));
    filter->clear(); // back to what the user had open
    QCOMPARE(shownTree(view), (QStringList{QStringLiteral("Alpha +"),
                                           QStringLiteral("  Alpha One"),
                                           QStringLiteral("    Deep"),
                                           QStringLiteral("Beta")}));
}

void ContentsPanelTests::clicksAndKeys()
{
    newPanel();
    Requests requests;
    requests.watch(panel.get());
    click(view, find(view, QStringLiteral("Alpha One")));
    QCOMPARE(requests.log, QStringList{QStringLiteral("point 0.1.5")});
    requests.log.clear();
    doubleClick(view, find(view, QStringLiteral("Beta")));
    QVERIFY2(requests.log.contains(QStringLiteral("line 9")), qPrintable(requests.log.join(", ")));
    QVERIFY(requests.log.contains(QStringLiteral("point 1.2.0")));
    requests.log.clear();
    view->setFocus();
    view->setCurrentIndex(find(view, QStringLiteral("Alpha")));
    QTest::keyClick(view, Qt::Key_Return);
    QCOMPARE(requests.log, QStringList{QStringLiteral("point 0.0.0")});
    requests.log.clear();
    QTest::keyClick(view, Qt::Key_Return, Qt::ShiftModifier); // also to the editor
    QCOMPARE(requests.log, (QStringList{QStringLiteral("point 0.0.0"), QStringLiteral("line 1")}));
    requests.log.clear();
    QTest::keyClick(view, Qt::Key_Escape);
    QCOMPARE(requests.log, QStringList{QStringLiteral("leave")});
}

void ContentsPanelTests::escapeInTheFilter()
{
    newPanel();
    Requests requests;
    requests.watch(panel.get());
    filter->setFocus();
    QTest::keyClicks(filter, QStringLiteral("beta"));
    QTest::keyClick(filter, Qt::Key_Escape); // clears first
    QCOMPARE(filter->text(), QString());
    QVERIFY(requests.log.isEmpty());
    QTest::keyClick(filter, Qt::Key_Escape); // then leaves
    QCOMPARE(requests.log, QStringList{QStringLiteral("leave")});
    QTest::keyClick(filter, Qt::Key_Down); // into the tree
    QVERIFY(view->hasFocus());
}

namespace
{
    struct ShowcaseWindow
    {
        std::unique_ptr<MainWindow> window;
        TocPanel *toc = nullptr;
        QTreeView *view = nullptr;
        PreviewWidget *preview = nullptr;
        CodeEditor *editor = nullptr;
        scribe::Document doc;

        bool open()
        {
            QSettings().clear();
            window = apptest::openWindow();
            toc = window->findChild<TocPanel *>();
            view = toc ? toc->findChild<QTreeView *>() : nullptr;
            preview = window->findChild<PreviewWidget *>();
            editor = window->findChild<CodeEditor *>();
            if (!toc || !view || !preview || !editor)
            {
                return false;
            }
            // A missing file would stop the test on an error dialog.
            if (!QFile::exists(QStringLiteral(SHOWCASE_FILE)))
            {
                qWarning("missing %s", SHOWCASE_FILE);
                return false;
            }
            window->openFile(QStringLiteral(SHOWCASE_FILE));
            QFile file(QStringLiteral(SHOWCASE_FILE));
            if (!file.open(QIODevice::ReadOnly))
            {
                return false;
            }
            doc = scribe::parse(QString::fromUtf8(file.readAll()));
            return QTest::qWaitFor(
                [&] {
                    return find(view, doc.toc.last().text).isValid() &&
                           preview->pageLayout() &&
                           preview->pageLayout()->contents().size() ==
                               static_cast<size_t>(doc.toc.size());
                },
                10000);
        }
        ~ShowcaseWindow()
        {
            if (editor)
            {
                editor->document()->setModified(false);
            }
        }
    };
} // namespace

void ContentsPanelTests::windowClickShowsThePage()
{
    ShowcaseWindow w;
    QVERIFY(w.open());
    // The panel lists the document's entries.
    QStringList titles;
    for (const QString &row : shownTree(w.view))
    {
        titles << row.trimmed().remove(QStringLiteral(" +"));
    }
    QStringList expected;
    for (const TocEntry &e : w.doc.toc)
    {
        expected << e.text;
    }
    QCOMPARE(titles, expected);
    // The last entry is on a later page than the first; clicking it shows it.
    const auto &contents = w.preview->pageLayout()->contents();
    QVERIFY(contents.back().point.page > 0);
    QCOMPARE(w.preview->firstVisiblePage(), 0);
    click(w.view, find(w.view, w.doc.toc.last().text));
    QTRY_COMPARE(w.preview->firstVisiblePage(), contents.back().point.page);
}

void ContentsPanelTests::windowDoubleClickGoesToTheLine()
{
    ShowcaseWindow w;
    QVERIFY(w.open());
    const TocEntry &entry = w.doc.toc.last();
    doubleClick(w.view, find(w.view, entry.text));
    QTRY_VERIFY(w.editor->hasFocus());
    QCOMPARE(w.editor->textCursor().blockNumber(), entry.line);
    QVERIFY(w.editor->textCursor().block().text().contains(entry.text));
}

void ContentsPanelTests::exportPdfHasTheBookmarks()
{
    ShowcaseWindow w;
    QVERIFY(w.open());
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("showcase.pdf"));
    answerSaveDialog(path);
    apptest::action(w.window.get(), QStringLiteral("Export PDF..."))->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(path) && w.window->statusBar()->currentMessage().startsWith(QStringLiteral("Exported")), 20000);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.contains("/Type /Outlines"));
    QVERIFY(pdf.contains("/PageMode /UseOutlines"));
#ifdef SCRIBE_TEST_HAVE_QTPDF
    QPdfDocument reader;
    QCOMPARE(reader.load(path), QPdfDocument::Error::None);
    QCOMPARE(reader.pageCount(), static_cast<int>(w.preview->pageLayout()->pages().size()));
    QPdfBookmarkModel model;
    model.setDocument(&reader);
    // Every entry, in order, on the page the preview has it on.
    QStringList titles;
    QList<int> pages;
    std::function<void(const QModelIndex &)> walk = [&](const QModelIndex &parent) {
        for (int r = 0; r < model.rowCount(parent); ++r)
        {
            const QModelIndex i = model.index(r, 0, parent);
            titles << model.data(i, int(QPdfBookmarkModel::Role::Title)).toString();
            pages << model.data(i, int(QPdfBookmarkModel::Role::Page)).toInt();
            walk(i);
        }
    };
    walk({});
    QStringList expected;
    QList<int> expectedPages;
    for (int i = 0; i < w.doc.toc.size(); ++i)
    {
        expected << w.doc.toc[i].text;
        expectedPages << w.preview->pageLayout()->contents()[static_cast<size_t>(i)].point.page;
    }
    QCOMPARE(titles, expected);
    QCOMPARE(pages, expectedPages);
#endif
}

// Written before the PDF writer moved into src/Rendering (shared with
// pf2monster), and passing on both.
void ContentsPanelTests::exportPdfPagesTitleAndText()
{
#ifdef SCRIBE_TEST_HAVE_QTPDF
    ShowcaseWindow w;
    QVERIFY(w.open());
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("pages.pdf"));
    answerSaveDialog(path);
    apptest::action(w.window.get(), QStringLiteral("Export PDF..."))->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(path) && w.window->statusBar()->currentMessage().startsWith(QStringLiteral("Exported")), 20000);
    QPdfDocument reader;
    QCOMPARE(reader.load(path), QPdfDocument::Error::None);
    const auto layout = w.preview->pageLayout();
    QCOMPARE(reader.pageCount(), static_cast<int>(layout->pages().size()));
    // The page size in whole points, as the PDF stores it.
    const QSizeF expected = QPageSize(QSizeF(layout->spec().width, layout->spec().height), QPageSize::Point).sizePoints();
    for (int i = 0; i < reader.pageCount(); ++i)
    {
        QCOMPARE(reader.pagePointSize(i), expected);
    }
    QVERIFY(!w.doc.title.simplified().isEmpty());
    QCOMPARE(reader.metaData(QPdfDocument::MetaDataField::Title).toString(), w.doc.title.simplified());
    // The text is text: the first and last contents entries are in it.
    QString text;
    for (int i = 0; i < reader.pageCount(); ++i)
    {
        text += reader.getAllText(i).text() + QLatin1Char('\n');
    }
    QVERIFY(text.simplified().contains(w.doc.toc.first().text.simplified(), Qt::CaseInsensitive));
    QVERIFY(text.simplified().contains(w.doc.toc.last().text.simplified(), Qt::CaseInsensitive));
#else
    QSKIP("QtPdf isn't installed");
#endif
}

void ContentsPanelTests::exportBookmarksFile()
{
    ShowcaseWindow w;
    QVERIFY(w.open());
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("index.info"));
    answerSaveDialog(path);
    apptest::action(w.window.get(), QStringLiteral("Export Bookmarks (index.info)..."))->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(path), 20000);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QStringList lines =
        QString::fromLatin1(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), w.doc.toc.size());
    for (int i = 0; i < lines.size(); ++i)
    {
        const int page = w.preview->pageLayout()->contents()[static_cast<size_t>(i)].point.page;
        QVERIFY2(lines[i].contains(QStringLiteral("/Page %1 ").arg(page + 1)), qPrintable(lines[i]));
        QVERIFY(lines[i].endsWith(QStringLiteral("/OUT pdfmark")));
    }
}

QTEST_MAIN(ContentsPanelTests)
#include "ContentsPanelTests.moc"
