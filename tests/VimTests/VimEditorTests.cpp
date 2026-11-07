// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Vim mode in the application's editor: the right-click menu (the Edit
// actions, labelled with Vim keys) and the Edit menu acting on Vim's
// Visual selection. Opens the main window; settings go to the test's own
// organization ("PF2eScribeNativeTest") under the XDG_CONFIG_HOME set by
// ctest.

#include "Editor/CodeEditor.h"
#include "MainWindow.h"
#include "VimEngine/VimEngine.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QMenu>
#include <QSettings>
#include <QTimer>
#include <QtTest>

#include <memory>

class VimEditorTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<MainWindow> window;
    CodeEditor *editor = nullptr;

    void openWindow(bool vimMode)
    {
        window.reset();
        QSettings().clear();
        QSettings().setValue(QStringLiteral("options/vimMotions"), vimMode);
        window = std::make_unique<MainWindow>();
        window->resize(1200, 800);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        editor = window->findChild<CodeEditor *>();
        QVERIFY(editor);
        QCOMPARE(editor->vim()->isEnabled(), vimMode);
        editor->setFocus();
    }
    void setText(const QString &text)
    {
        if (editor->vim()->isEnabled())
        {
            editor->vim()->runKeys(QStringLiteral("<Esc>"));
        }
        editor->setPlainText(text);
        if (editor->vim()->isEnabled())
        {
            editor->vim()->runKeys(QStringLiteral("<Esc>gg0"));
        }
    }
    void keys(const QString &k) { editor->vim()->runKeys(k); }

    // Right-clicks in the editor; returns the menu's items as
    // "text[TAB key] (off)" and triggers the one whose text (before any
    // TAB) is `choose`, if given.
    QStringList rightClick(const QString &choose = {}, bool mouseFirst = false)
    {
        QStringList items;
        QTimer::singleShot(100, this, [&items, choose] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
            {
                return;
            }
            QAction *chosen = nullptr;
            for (QAction *a : menu->actions())
            {
                if (a->isSeparator())
                {
                    items << QStringLiteral("---");
                    continue;
                }
                const QString text = a->text().remove(QLatin1Char('&'));
                items << text + (a->isEnabled() ? QString() : QStringLiteral(" (off)"));
                if (!choose.isEmpty() && text.section(QLatin1Char('\t'), 0, 0) == choose)
                {
                    chosen = a;
                }
            }
            menu->close();
            if (chosen)
            {
                chosen->trigger();
            }
        });
        const QPoint at = editor->cursorRect().center();
        if (mouseFirst)
        {
            QTest::mouseClick(editor->viewport(), Qt::RightButton, {}, at);
        }
        QContextMenuEvent event(QContextMenuEvent::Mouse, at,
                                editor->viewport()->mapToGlobal(at));
        QApplication::sendEvent(editor->viewport(), &event);
        QTest::qWait(200);
        return items;
    }

    private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("PF2eScribeNativeTest"));
        QCoreApplication::setApplicationName(QStringLiteral("VimEditorTests"));
    }
    void cleanupTestCase()
    {
        if (editor)
        {
            editor->document()->setModified(false); // no "save changes?"
        }
        window.reset();
        QSettings().clear();
    }

    void menuShowsVimKeys();
    void menuPasteReplacesVisualSelection();
    void menuCopyAndCutUseVisualSelection();
    void editMenuPasteReplacesVisualSelection();
    void withoutVimModeMenuIsNormal();
};

void VimEditorTests::menuShowsVimKeys()
{
    openWindow(true);
    setText(QStringLiteral("show me"));
    keys(QStringLiteral("viw"));
    QGuiApplication::clipboard()->setText(QStringLiteral("x"));
    const QStringList items = rightClick();
    const QStringList expected{
        QStringLiteral("Undo\tu (off)"),       QStringLiteral("Redo\tCtrl+R (off)"),
        QStringLiteral("---"),                 QStringLiteral("Cut\t\"+d"),
        QStringLiteral("Copy\tCtrl+Ins"),      QStringLiteral("Paste\tShift+Ins"),
        QStringLiteral("Delete\t\"_d"),        QStringLiteral("---"),
        QStringLiteral("Select All\tggVG")};
    QCOMPARE(items, expected);
    // No selection: Copy, Cut and Delete greyed out, Paste not.
    keys(QStringLiteral("<Esc>"));
    const QStringList normal = rightClick();
    QVERIFY(normal.contains(QStringLiteral("Copy\tCtrl+Ins (off)")));
    QVERIFY(normal.contains(QStringLiteral("Paste\tShift+Ins")));
}

void VimEditorTests::menuPasteReplacesVisualSelection()
{
    openWindow(true);
    for (const bool mouseFirst : {false, true})
    {
        setText(QStringLiteral("one two three"));
        QGuiApplication::clipboard()->setText(QStringLiteral("2"));
        keys(QStringLiteral("wviw"));
        rightClick(QStringLiteral("Paste"), mouseFirst);
        QCOMPARE(editor->toPlainText(), QStringLiteral("one 2 three"));
    }
}

void VimEditorTests::menuCopyAndCutUseVisualSelection()
{
    openWindow(true);
    setText(QStringLiteral("keep cutme"));
    keys(QStringLiteral("viw"));
    rightClick(QStringLiteral("Copy"), true);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("keep"));
    keys(QStringLiteral("wviw"));
    rightClick(QStringLiteral("Cut"), true);
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep "));
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("cutme"));
}

void VimEditorTests::editMenuPasteReplacesVisualSelection()
{
    openWindow(true);
    setText(QStringLiteral("aa bb"));
    QGuiApplication::clipboard()->setText(QStringLiteral("ZZ"));
    keys(QStringLiteral("wviw"));
    QAction *paste = nullptr;
    for (QAction *a : window->findChildren<QAction *>())
    {
        if (a->text().remove(QLatin1Char('&')) == QStringLiteral("Paste"))
        {
            paste = a;
        }
    }
    QVERIFY(paste);
    paste->trigger();
    QCOMPARE(editor->toPlainText(), QStringLiteral("aa ZZ"));
}

void VimEditorTests::withoutVimModeMenuIsNormal()
{
    openWindow(false);
    editor->setPlainText(QStringLiteral("aaa bbb ccc"));
    QTextCursor c = editor->textCursor();
    c.setPosition(4);
    c.setPosition(7, QTextCursor::KeepAnchor);
    editor->setTextCursor(c);
    QGuiApplication::clipboard()->setText(QStringLiteral("B"));
    const QStringList items = rightClick();
    QVERIFY2(items.contains(QStringLiteral("Paste")), qPrintable(items.join(" | ")));
    QVERIFY(!items.join(QString()).contains(QLatin1Char('\t')));
    rightClick(QStringLiteral("Paste"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("aaa B ccc"));
}

QTEST_MAIN(VimEditorTests)
#include "VimEditorTests.moc"
