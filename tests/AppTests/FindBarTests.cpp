// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The editor's find bar on its own (an editor and the bar, no main window):
// match count and current match, next/previous with wrap-around, match
// case, whole words, regular expressions, replace and replace all (with
// captured groups), and closing.

#include "Editor/CodeEditor.h"
#include "Editor/FindBar.h"
#include "VimEngine/VimEngine.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtTest>

#include <memory>

class FindBarTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<QWidget> host;
    CodeEditor *editor = nullptr;
    FindBar *bar = nullptr;
    QLineEdit *findField = nullptr;
    QLineEdit *replaceField = nullptr;
    QLabel *status = nullptr;

    template <typename T> T *child(const QString &text)
    {
        for (T *w : bar->findChildren<T *>())
        {
            if (w->text() == text)
            {
                return w;
            }
        }
        return nullptr;
    }
    QToolButton *option(const char *text) { return child<QToolButton>(QString::fromLatin1(text)); }
    QString selected() const { return editor->textCursor().selectedText(); }
    int at() const { return editor->textCursor().selectionStart(); }
    void typeFind(const QString &text)
    {
        findField->clear();
        QTest::keyClicks(findField, text);
    }
    void enter(Qt::KeyboardModifiers mods = Qt::NoModifier, QLineEdit *field = nullptr)
    {
        QTest::keyClick(field ? field : findField, Qt::Key_Return, mods);
    }

    private slots:
    void init()
    {
        host = std::make_unique<QWidget>();
        auto *layout = new QVBoxLayout(host.get());
        editor = new CodeEditor;
        editor->setVimEnabled(false);
        bar = new FindBar(editor);
        layout->addWidget(editor);
        layout->addWidget(bar);
        host->resize(800, 500);
        host->show();
        QVERIFY(QTest::qWaitForWindowExposed(host.get()));
        for (QLineEdit *f : bar->findChildren<QLineEdit *>())
        {
            (f->placeholderText() == QStringLiteral("Find") ? findField : replaceField) = f;
        }
        status = bar->findChild<QLabel *>();
        QVERIFY(findField && replaceField && status);
    }
    void cleanup() { host.reset(); }

    void countsAndCurrentMatch();
    void nextPreviousWrapAround();
    void matchCase();
    void wholeWords();
    void regularExpressions();
    void noResults();
    void selectionBecomesSearchText();
    void replaceOne();
    void replaceAllIsOneUndoStep();
    void replaceWithCapturedGroups();
    void escapeCloses();
    void vimModePutsCursorOnMatch();
};

void FindBarTests::countsAndCurrentMatch()
{
    editor->setPlainText(QStringLiteral("cat dog cat bird cat"));
    bar->openFind();
    QVERIFY(bar->isVisible());
    typeFind(QStringLiteral("cat"));
    QCOMPARE(status->text(), QStringLiteral("1 of 3"));
    QCOMPARE(selected(), QStringLiteral("cat"));
    QCOMPARE(at(), 0);
}

void FindBarTests::nextPreviousWrapAround()
{
    editor->setPlainText(QStringLiteral("cat dog cat bird cat"));
    bar->openFind();
    typeFind(QStringLiteral("cat"));
    enter();
    QCOMPARE(status->text(), QStringLiteral("2 of 3"));
    QCOMPARE(at(), 8);
    enter();
    QCOMPARE(at(), 17);
    enter(); // wraps
    QCOMPARE(status->text(), QStringLiteral("1 of 3"));
    QCOMPARE(at(), 0);
    enter(Qt::ShiftModifier); // back, wrapping the other way
    QCOMPARE(status->text(), QStringLiteral("3 of 3"));
    bar->findPrevious();
    QCOMPARE(status->text(), QStringLiteral("2 of 3"));
}

void FindBarTests::matchCase()
{
    editor->setPlainText(QStringLiteral("Cat cat CAT"));
    bar->openFind();
    typeFind(QStringLiteral("cat"));
    QCOMPARE(status->text(), QStringLiteral("1 of 3"));
    option("Aa")->click();
    QCOMPARE(status->text(), QStringLiteral("1 of 1"));
    QCOMPARE(at(), 4);
}

void FindBarTests::wholeWords()
{
    editor->setPlainText(QStringLiteral("cat catalog cat"));
    bar->openFind();
    typeFind(QStringLiteral("cat"));
    QCOMPARE(status->text(), QStringLiteral("1 of 3"));
    option("W")->click();
    QCOMPARE(status->text(), QStringLiteral("1 of 2"));
    enter();
    QCOMPARE(at(), 12);
}

void FindBarTests::regularExpressions()
{
    editor->setPlainText(QStringLiteral("cat cot c.t"));
    bar->openFind();
    typeFind(QStringLiteral("c.t"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1")); // literal "c.t"
    QCOMPARE(at(), 8);
    option(".*")->click();
    QCOMPARE(status->text(), QStringLiteral("1 of 3"));
    typeFind(QStringLiteral("c(")); // unbalanced
    QCOMPARE(status->text(), QStringLiteral("Invalid pattern"));
}

void FindBarTests::noResults()
{
    editor->setPlainText(QStringLiteral("cat"));
    bar->openFind();
    typeFind(QStringLiteral("zebra"));
    QCOMPARE(status->text(), QStringLiteral("No results"));
}

void FindBarTests::selectionBecomesSearchText()
{
    editor->setPlainText(QStringLiteral("find the dragon here"));
    QTextCursor c = editor->textCursor();
    c.setPosition(9);
    c.setPosition(15, QTextCursor::KeepAnchor);
    editor->setTextCursor(c);
    bar->openFind();
    QCOMPARE(findField->text(), QStringLiteral("dragon"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1"));
}

void FindBarTests::replaceOne()
{
    editor->setPlainText(QStringLiteral("cat dog cat"));
    bar->openReplace();
    QVERIFY(replaceField->isVisible());
    typeFind(QStringLiteral("cat"));
    QTest::keyClicks(replaceField, QStringLiteral("lion"));
    child<QPushButton>(QStringLiteral("Replace"))->click();
    QCOMPARE(editor->toPlainText(), QStringLiteral("lion dog cat"));
    QCOMPARE(status->text(), QStringLiteral("1 of 1")); // on to the next one
    enter(Qt::NoModifier, replaceField); // Enter in the replace field replaces
    QCOMPARE(editor->toPlainText(), QStringLiteral("lion dog lion"));
}

void FindBarTests::replaceAllIsOneUndoStep()
{
    editor->setPlainText(QStringLiteral("cat dog cat bird cat"));
    bar->openReplace();
    typeFind(QStringLiteral("cat"));
    QTest::keyClicks(replaceField, QStringLiteral("owl"));
    child<QPushButton>(QStringLiteral("Replace All"))->click();
    QCOMPARE(editor->toPlainText(), QStringLiteral("owl dog owl bird owl"));
    QCOMPARE(status->text(), QStringLiteral("Replaced 3"));
    editor->undo();
    QCOMPARE(editor->toPlainText(), QStringLiteral("cat dog cat bird cat"));
}

void FindBarTests::replaceWithCapturedGroups()
{
    editor->setPlainText(QStringLiteral("bob@home ann@work"));
    bar->openReplace();
    option(".*")->click();
    typeFind(QStringLiteral("(\\w+)@(\\w+)"));
    QTest::keyClicks(replaceField, QStringLiteral("\\2 has $1"));
    child<QPushButton>(QStringLiteral("Replace All"))->click();
    QCOMPARE(editor->toPlainText(), QStringLiteral("home has bob work has ann"));
}

void FindBarTests::escapeCloses()
{
    editor->setPlainText(QStringLiteral("cat"));
    bar->openFind();
    typeFind(QStringLiteral("cat"));
    QTest::keyClick(findField, Qt::Key_Escape);
    QVERIFY(!bar->isVisible());
    // F3 / Find Next with the bar closed opens it again.
    bar->findNext();
    QVERIFY(bar->isVisible());
    QCOMPARE(findField->text(), QStringLiteral("cat"));
}

void FindBarTests::vimModePutsCursorOnMatch()
{
    // In Vim mode a selection would start Visual mode: the cursor goes on
    // the match instead.
    editor->setVimEnabled(true);
    editor->setPlainText(QStringLiteral("one cat"));
    bar->openFind();
    typeFind(QStringLiteral("cat"));
    QCOMPARE(editor->textCursor().position(), 4);
    QVERIFY(!editor->textCursor().hasSelection());
    QVERIFY(!editor->vim()->inVisualMode());
}

QTEST_MAIN(FindBarTests)
#include "FindBarTests.moc"
