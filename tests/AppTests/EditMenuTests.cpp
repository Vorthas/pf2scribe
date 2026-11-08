// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Edit > Undo, Redo, Cut, Copy, Paste, Delete and Select All act on the side
// with the keyboard: the editor, a text field (such as the contents filter)
// or the preview (Copy and Select All only); they're greyed out when they
// can't apply; in Vim mode they run Vim commands.

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"
#include "VimEngine/VimEngine.h"
#include "Widgets/PreviewWidget.h"

#include <QApplication>
#include <QClipboard>
#include <QLineEdit>

class EditMenuTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<MainWindow> window;
    CodeEditor *editor = nullptr;

    QAction *act(const char *text) { return apptest::action(window.get(), QString::fromLatin1(text)); }
    void run(const char *text)
    {
        QAction *a = act(text);
        QVERIFY2(a, text);
        QVERIFY2(a->isEnabled(), qPrintable(QStringLiteral("%1 is greyed out").arg(QString::fromLatin1(text))));
        a->trigger();
        apptest::settle();
    }
    void open(bool vimMode)
    {
        window.reset();
        QSettings().clear();
        QSettings().setValue(QStringLiteral("options/vimMotions"), vimMode);
        window = apptest::openWindow();
        editor = window->findChild<CodeEditor *>();
        QVERIFY(editor);
        editor->setFocus();
        apptest::settle();
    }
    void select(int from, int to)
    {
        QTextCursor c = editor->textCursor();
        c.setPosition(from);
        c.setPosition(to, QTextCursor::KeepAnchor);
        editor->setTextCursor(c);
        apptest::settle();
    }

    private slots:
    void initTestCase() { apptest::useTestSettings("EditMenuTests"); }
    void cleanup()
    {
        if (editor)
        {
            editor->document()->setModified(false); // no "save changes?"
        }
        window.reset();
        editor = nullptr;
    }

    void editorCopyCutPaste();
    void editorDeleteUndoRedo();
    void editorSelectAll();
    void greyedOutWhenTheyCantApply();
    void textFieldGetsTheCommands();
    void previewHasOnlyCopyAndSelectAll();
    void vimModeRunsVimCommands();
};

void EditMenuTests::editorCopyCutPaste()
{
    open(false);
    editor->setPlainText(QStringLiteral("alpha beta"));
    select(6, 10);
    run("Copy");
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("beta"));
    run("Cut");
    QCOMPARE(editor->toPlainText(), QStringLiteral("alpha "));
    run("Paste");
    QCOMPARE(editor->toPlainText(), QStringLiteral("alpha beta"));
    // Paste replaces a selection.
    QGuiApplication::clipboard()->setText(QStringLiteral("ALPHA"));
    select(0, 5);
    run("Paste");
    QCOMPARE(editor->toPlainText(), QStringLiteral("ALPHA beta"));
}

void EditMenuTests::editorDeleteUndoRedo()
{
    open(false);
    editor->setPlainText(QStringLiteral("keep drop"));
    QGuiApplication::clipboard()->setText(QStringLiteral("clip"));
    select(4, 9);
    run("Delete");
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep"));
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("clip")); // untouched
    run("Undo");
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep drop"));
    run("Redo");
    QCOMPARE(editor->toPlainText(), QStringLiteral("keep"));
}

void EditMenuTests::editorSelectAll()
{
    open(false);
    editor->setPlainText(QStringLiteral("one\ntwo"));
    run("Select All");
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("one two"));
}

void EditMenuTests::greyedOutWhenTheyCantApply()
{
    open(false);
    editor->setPlainText(QStringLiteral("text"));
    select(0, 0);
    QGuiApplication::clipboard()->clear();
    apptest::settle();
    QVERIFY(!act("Cut")->isEnabled());
    QVERIFY(!act("Copy")->isEnabled());
    QVERIFY(!act("Delete")->isEnabled());
    QVERIFY(!act("Paste")->isEnabled());
    QVERIFY(act("Select All")->isEnabled());
    select(0, 2);
    QGuiApplication::clipboard()->setText(QStringLiteral("x"));
    apptest::settle();
    QVERIFY(act("Cut")->isEnabled());
    QVERIFY(act("Copy")->isEnabled());
    QVERIFY(act("Delete")->isEnabled());
    QVERIFY(act("Paste")->isEnabled());
}

void EditMenuTests::textFieldGetsTheCommands()
{
    open(false);
    editor->setPlainText(QStringLiteral("editor text"));
    QLineEdit *filter = nullptr;
    for (QLineEdit *field : window->findChildren<QLineEdit *>())
    {
        if (field->placeholderText() == QStringLiteral("Filter"))
        {
            filter = field;
        }
    }
    QVERIFY2(filter, "the contents panel's filter field");
    if (!filter->isVisible())
    {
        apptest::action(window.get(), QStringLiteral("Contents"))->trigger();
        apptest::settle();
    }
    filter->setFocus();
    QTest::keyClicks(filter, QStringLiteral("dragon"));
    apptest::settle();
    run("Select All");
    QCOMPARE(filter->selectedText(), QStringLiteral("dragon"));
    run("Cut");
    QCOMPARE(filter->text(), QString());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("dragon"));
    run("Paste");
    QCOMPARE(filter->text(), QStringLiteral("dragon"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("editor text")); // not the editor
}

void EditMenuTests::previewHasOnlyCopyAndSelectAll()
{
    open(false);
    auto *preview = window->findChild<PreviewWidget *>();
    QVERIFY(preview);
    QVERIFY(QTest::qWaitFor([&] { return preview->pageLayout() != nullptr; }, 10000));
    preview->setFocus();
    apptest::settle();
    QVERIFY(!act("Cut")->isEnabled());
    QVERIFY(!act("Paste")->isEnabled());
    QVERIFY(!act("Delete")->isEnabled());
    QVERIFY(!act("Undo")->isEnabled());
    QVERIFY(!act("Copy")->isEnabled()); // nothing selected yet
    run("Select All");
    QVERIFY(preview->hasSelection());
    QGuiApplication::clipboard()->clear();
    run("Copy");
    QVERIFY(!QGuiApplication::clipboard()->text().isEmpty());
}

void EditMenuTests::vimModeRunsVimCommands()
{
    open(true);
    VimEngine *vim = editor->vim();
    QVERIFY(vim->isEnabled());
    editor->setPlainText(QStringLiteral("one two"));
    vim->runKeys(QStringLiteral("<Esc>gg0viw"));
    apptest::settle();
    run("Copy"); // "+y
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("one"));
    QVERIFY(!vim->inVisualMode());
    vim->runKeys(QStringLiteral("wdw"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("one "));
    run("Undo"); // u
    QCOMPARE(editor->toPlainText(), QStringLiteral("one two"));
    run("Select All"); // ggVG
    QVERIFY(vim->inVisualMode());
    run("Delete"); // "_d
    QCOMPARE(editor->toPlainText(), QString());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("one"));
}

QTEST_MAIN(EditMenuTests)
#include "EditMenuTests.moc"
