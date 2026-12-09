// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// How the window schedules renders (MainWindow's build thread, generations,
// cancelling and the quiet swap), as seen from outside:
//   - typing never swaps the preview while keys are still coming; once
//     typing pauses, the newest text is shown, once;
//   - a finished render waits for a short quiet spell after the last key;
//   - opening a file or changing the theme shows its render at once;
//   - closing the window mid-render, or with a finished render not yet
//     shown, returns promptly and frees everything (run this suite under
//     AddressSanitizer after touching the scheduling).

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"
#include "VimEngine/VimEngine.h"
#include "Widgets/PreviewWidget.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QFile>
#include <QPainter>
#include <QTemporaryDir>

#include <chrono>
#include <thread>

namespace
{
    // A document that takes a noticeable time to lay out.
    QString bigDocument()
    {
        QString text = QStringLiteral("title (\nBig\n)\n");
        for (int i = 0; i < 300; ++i)
        {
            text += QStringLiteral(
                        "## Section %1\nSome body text that runs on for a while, so "
                        "the layout has real lines to break and pages to fill.\n\n"
                        "item (\n# Thing %1\n## Creature %2\n-\n;Uncommon,Medium\n"
                        "**Perception** +%2\n)\n\n")
                        .arg(i)
                        .arg(i % 20);
        }
        return text;
    }

    QString shownText(PreviewWidget *preview)
    {
        const auto layout = preview->pageLayout();
        return layout ? layout->plainText().text : QString();
    }
} // namespace

class RenderSchedulingTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<MainWindow> window;
    CodeEditor *editor = nullptr;
    PreviewWidget *preview = nullptr;
    int swaps = 0;           // layouts shown since the last reset
    QElapsedTimer lastSwap;  // when the last one was shown

    void open()
    {
        window.reset();
        QSettings().clear();
        window = apptest::openWindow();
        editor = window->findChild<CodeEditor *>();
        preview = window->findChild<PreviewWidget *>();
        QVERIFY(editor && preview);
        QVERIFY(!editor->vim()->isEnabled());
        connect(preview, &PreviewWidget::layoutChanged, this, [this] {
            ++swaps;
            lastSwap.start();
        });
        editor->setFocus();
    }
    // Replaces the text as a paste would, and waits for it to be shown.
    void setTextAndWait(const QString &text, const QString &marker)
    {
        editor->selectAll();
        editor->insertPlainText(text);
        QTRY_VERIFY_WITH_TIMEOUT(shownText(preview).contains(marker), 20000);
        QTest::qWait(400); // let anything left over settle
        swaps = 0;
    }

    private slots:
    void initTestCase() { apptest::useTestSettings("RenderSchedulingTests"); }
    // Qt's warning about the lazy layout timer the build thread can't
    // start (it has no event dispatcher) is dropped, not printed.
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("^QBasicTimer::start"))); }
    void cleanup()
    {
        if (editor)
        {
            editor->document()->setModified(false);
        }
        window.reset();
        editor = nullptr;
        preview = nullptr;
    }
    void cleanupTestCase() { QSettings().clear(); }

    void noSwapWhileTyping();
    void swapWaitsForAQuietSpell();
    void newestTextWinsOverASlowRender();
    void themeChangeShowsAtOnce();
    void openingAFileShowsIt();
    void closeDuringARender();
    void closeWithAFinishedRenderNotShown();
};

void RenderSchedulingTests::noSwapWhileTyping()
{
    open();
    setTextAndWait(QStringLiteral("Start\n"), QStringLiteral("Start"));
    QTextCursor end = editor->textCursor();
    end.movePosition(QTextCursor::End);
    editor->setTextCursor(end);
    // Keys every 60 ms for over a second: faster than the 300 ms quiet spell.
    const QString typed = QStringLiteral("abcdefghijklmnopqrst");
    for (const QChar c : typed)
    {
        QTest::keyClick(editor, c.toLatin1());
        QTest::qWait(60);
    }
    QCOMPARE(swaps, 0);
    QVERIFY(!shownText(preview).contains(typed));
    // Then the final text, shown once.
    QTRY_VERIFY_WITH_TIMEOUT(shownText(preview).contains(QStringLiteral("Start\n") + typed) ||
                                 shownText(preview).contains(typed),
                             5000);
    QTest::qWait(500);
    QCOMPARE(swaps, 1);
}

void RenderSchedulingTests::swapWaitsForAQuietSpell()
{
    open();
    setTextAndWait(QStringLiteral("Short\n"), QStringLiteral("Short"));
    QElapsedTimer sinceKey;
    QTest::keyClick(editor, 'z');
    sinceKey.start();
    QTRY_VERIFY_WITH_TIMEOUT(swaps == 1, 5000);
    const qint64 waited = sinceKey.elapsed() - lastSwap.elapsed();
    // A small document builds in well under 300 ms; the swap still waits.
    QVERIFY2(waited >= 290, qPrintable(QStringLiteral("shown %1 ms after the key").arg(waited)));
    QVERIFY2(waited < 2000, qPrintable(QStringLiteral("shown %1 ms after the key").arg(waited)));
}

void RenderSchedulingTests::newestTextWinsOverASlowRender()
{
    open();
    setTextAndWait(bigDocument() + QStringLiteral("FIRSTMARK\n"), QStringLiteral("FIRSTMARK"));
    QTextCursor end = editor->textCursor();
    end.movePosition(QTextCursor::End);
    editor->setTextCursor(end);
    // Two edits, the second while the first one's render is under way.
    QTest::keyClicks(editor, QStringLiteral("SECONDMARK"));
    QTest::qWait(250); // its build has started (100 ms delay)
    QTest::keyClicks(editor, QStringLiteral("THIRDMARK"));
    QTRY_VERIFY_WITH_TIMEOUT(shownText(preview).contains(QStringLiteral("THIRDMARK")), 20000);
    QTest::qWait(1500);
    QCOMPARE(swaps, 1); // the superseded render was never shown
    QVERIFY(shownText(preview).contains(QStringLiteral("SECONDMARKTHIRDMARK")));
}

void RenderSchedulingTests::themeChangeShowsAtOnce()
{
    open();
    setTextAndWait(QStringLiteral("Colour test"), QStringLiteral("Colour test"));
    auto pageColour = [this] {
        const auto layout = preview->pageLayout();
        QImage image(20, 20, QImage::Format_ARGB32);
        QPainter p(&image);
        layout->paintPage(p, 0);
        p.end();
        return image.pixelColor(10, 10);
    };
    const QColor before = pageColour();
    QElapsedTimer sinceKey;
    QTest::keyClick(editor, 'x'); // typing just now...
    sinceKey.start();
    // ...but a theme change is shown as soon as it's built, without waiting
    // for the 300 ms quiet spell after the key.
    apptest::menu(window.get(), QStringLiteral("Themes"))->actions().at(2)->trigger(); // Starfinder
    QTRY_VERIFY_WITH_TIMEOUT(pageColour() != before, 5000);
    QVERIFY2(sinceKey.elapsed() - lastSwap.elapsed() < 280,
             qPrintable(QStringLiteral("shown %1 ms after the key")
                            .arg(sinceKey.elapsed() - lastSwap.elapsed())));
    QCOMPARE(pageColour(), scribe::Theme::starfinder().pageBg);
    QVERIFY(shownText(preview).contains(QStringLiteral("Colour testx")));
}

void RenderSchedulingTests::openingAFileShowsIt()
{
    open();
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("doc.md"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("title (\nOpened Title\n)\n# Opened ((Opened))\nOpened body\n");
    }
    window->openFile(path);
    QTRY_VERIFY_WITH_TIMEOUT(shownText(preview).contains(QStringLiteral("Opened body")), 10000);
    QVERIFY(window->windowTitle().contains(QStringLiteral("Opened Title")));
    QVERIFY(window->windowTitle().contains(QStringLiteral("doc.md")));
    QVERIFY(window->statusBar()->currentMessage().contains(QStringLiteral("page")));
}

void RenderSchedulingTests::closeDuringARender()
{
    open();
    editor->selectAll();
    editor->insertPlainText(bigDocument());
    QTest::qWait(150); // the build has started
    editor->document()->setModified(false);
    QElapsedTimer closing;
    closing.start();
    window.reset(); // cancels and waits for the build thread
    editor = nullptr;
    preview = nullptr;
    QVERIFY2(closing.elapsed() < 3000, qPrintable(QStringLiteral("%1 ms").arg(closing.elapsed())));
}

void RenderSchedulingTests::closeWithAFinishedRenderNotShown()
{
    open();
    setTextAndWait(QStringLiteral("Small\n"), QStringLiteral("Small"));
    // A render that finishes while the event loop isn't running: its result
    // is queued for the window when the window goes away.
    apptest::menu(window.get(), QStringLiteral("Themes"))->actions().at(1)->trigger();
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    editor->document()->setModified(false);
    window.reset();
    editor = nullptr;
    preview = nullptr;
    QTest::qWait(100); // anything still queued runs or is dropped here
}

QTEST_MAIN(RenderSchedulingTests)
#include "RenderSchedulingTests.moc"
