// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The Vim engine on a plain QPlainTextEdit, without the rest of the app.
//   cases   the cases in engine_cases.txt (Vim's own results, see
//           check_with_vim.py), typed as keys without mappings
//   others  real key presses: what Vim's headless mode can't check
//           (clipboard, modified arrow keys, paging, mappings, shortcuts)

#include "VimEngine/VimEngine.h"

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QtTest>

#include <memory>

namespace
{
    // A text field with Vim mode, wired the way the app's editor is.
    class VimEdit : public QPlainTextEdit
    {
        public:
        VimEdit() : vim(new VimEngine(this)) { vim->setEnabled(true); }
        VimEngine *vim;

        protected:
        bool event(QEvent *e) override
        {
            if (e->type() == QEvent::ShortcutOverride &&
                vim->wantsShortcut(static_cast<QKeyEvent *>(e)))
            {
                e->accept();
                return true;
            }
            return QPlainTextEdit::event(e);
        }
        void keyPressEvent(QKeyEvent *e) override
        {
            if (!vim->handleKey(e))
            {
                QPlainTextEdit::keyPressEvent(e);
            }
        }
    };

    // "ab|c\\nd" -> text "abc\nd", cursor 2.
    std::pair<QString, int> splitCursor(QString text)
    {
        text.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
        text.replace(QStringLiteral("\\t"), QStringLiteral("\t"));
        const int at = static_cast<int>(text.indexOf(QLatin1Char('|')));
        text.remove(at, 1);
        return {text, at};
    }

    QString withCursor(const QString &text, int at)
    {
        QString shown = text;
        shown.insert(at, QLatin1Char('|'));
        shown.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        shown.replace(QLatin1Char('\t'), QStringLiteral("\\t"));
        return shown;
    }
} // namespace

class VimEngineTests : public QObject
{
    Q_OBJECT

    std::unique_ptr<VimEdit> edit;

    // A fresh field with `text` ("|" for the cursor), in Normal mode.
    void start(const QString &text)
    {
        edit = std::make_unique<VimEdit>();
        edit->resize(600, 400);
        edit->show();
        const auto [plain, at] = splitCursor(text);
        edit->setPlainText(plain);
        QTextCursor c = edit->textCursor();
        c.setPosition(at);
        edit->setTextCursor(c);
        edit->setFocus();
    }
    QString state() const
    {
        return withCursor(edit->toPlainText(), edit->textCursor().position());
    }
    void press(Qt::Key key, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QTest::keyClick(edit.get(), key, mods);
    }
    void type(const QString &keys) { edit->vim->runKeys(keys); }

    private slots:
    void cases_data();
    void cases();

    void shiftArrowsMoveByWord();
    void ctrlArrowsMoveByWORD();
    void ctrlHomeEnd();
    void plainAndUnmodifiedArrows();
    void pageKeys();
    void shiftInsertPastesOverSelection();
    void shiftInsertInNormalAndInsertMode();
    void ctrlInsertCopies();
    void mappings();
    void claimsShortcuts();
};

void VimEngineTests::cases_data()
{
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("keys");
    QTest::addColumn<QString>("after");
    QTest::addColumn<QString>("gap"); // why it's expected to fail, or empty
    QFile file(QStringLiteral(VIM_CASES_FILE));
    QVERIFY2(file.open(QIODevice::ReadOnly), VIM_CASES_FILE);
    int count = 0;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n')))
    {
        if (line.trimmed().isEmpty() || line.startsWith(QLatin1Char('#')))
        {
            continue;
        }
        const QStringList f = line.split(QLatin1Char('\t'));
        QVERIFY2(f.size() == 4 || f.size() == 5, qPrintable("bad line: " + line));
        QTest::newRow(qPrintable(f[0])) << f[1] << f[2] << f[3] << f.value(4);
        ++count;
    }
    QVERIFY(count > 0);
}

void VimEngineTests::cases()
{
    QFETCH(QString, before);
    QFETCH(QString, keys);
    QFETCH(QString, after);
    QFETCH(QString, gap);
    start(before);
    type(keys);
    if (!gap.isEmpty())
    {
        QEXPECT_FAIL("", qPrintable(gap), Continue);
    }
    QCOMPARE(state(), after);
}

void VimEngineTests::shiftArrowsMoveByWord()
{
    start(QStringLiteral("foo.bar baz-qux end|"));
    type(QStringLiteral("a")); // Insert mode at the very end
    press(Qt::Key_Left, Qt::ShiftModifier);
    QCOMPARE(state(), QStringLiteral("foo.bar baz-qux |end"));
    press(Qt::Key_Left, Qt::ShiftModifier);
    press(Qt::Key_Left, Qt::ShiftModifier);
    QCOMPARE(state(), QStringLiteral("foo.bar baz|-qux end"));
    press(Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(state(), QStringLiteral("foo.bar baz-|qux end"));
    QTest::keyClicks(edit.get(), QStringLiteral("X"));
    QCOMPARE(state(), QStringLiteral("foo.bar baz-X|qux end"));
    type(QStringLiteral("<Esc>0"));
    press(Qt::Key_Right, Qt::ShiftModifier); // Normal mode: "w"
    QCOMPARE(state(), QStringLiteral("foo|.bar baz-Xqux end"));
}

void VimEngineTests::ctrlArrowsMoveByWORD()
{
    start(QStringLiteral("foo.bar baz-qux end|"));
    type(QStringLiteral("a"));
    press(Qt::Key_Left, Qt::ControlModifier);
    press(Qt::Key_Left, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("foo.bar |baz-qux end"));
    press(Qt::Key_Right, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("foo.bar baz-qux |end"));
    type(QStringLiteral("<Esc>0"));
    QTest::keyClick(edit.get(), Qt::Key_2);
    press(Qt::Key_Right, Qt::ControlModifier); // "2W"
    QCOMPARE(state(), QStringLiteral("foo.bar baz-qux |end"));
    type(QStringLiteral("0d"));
    press(Qt::Key_Right, Qt::ControlModifier); // "dW"
    QCOMPARE(state(), QStringLiteral("|baz-qux end"));
    // Across lines in Insert mode.
    start(QStringLiteral("first line\n|second"));
    type(QStringLiteral("i"));
    press(Qt::Key_Left, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("first |line\\nsecond"));
}

void VimEngineTests::ctrlHomeEnd()
{
    start(QStringLiteral("one\n|two\nthree"));
    press(Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("one\\ntwo\\nthre|e"));
    press(Qt::Key_Home, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("|one\\ntwo\\nthree"));
    QTest::keyClick(edit.get(), Qt::Key_2);
    press(Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("one\\ntw|o\\nthree"));
    type(QStringLiteral("i"));
    press(Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("one\\ntwo\\nthree|"));
    press(Qt::Key_Home, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("|one\\ntwo\\nthree"));
}

void VimEngineTests::plainAndUnmodifiedArrows()
{
    start(QStringLiteral("|abc\ndef"));
    press(Qt::Key_Right);
    QCOMPARE(state(), QStringLiteral("a|bc\\ndef"));
    press(Qt::Key_Down);
    QCOMPARE(state(), QStringLiteral("abc\\nd|ef"));
    // No meaning in Vim: still a plain arrow.
    press(Qt::Key_Up, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("a|bc\\ndef"));
}

void VimEngineTests::pageKeys()
{
    QString many;
    for (int n = 0; n < 300; ++n)
    {
        many += QStringLiteral("line %1\n").arg(n);
    }
    start(QLatin1Char('|') + many);
    press(Qt::Key_Down, Qt::ShiftModifier);
    const int page = edit->textCursor().blockNumber();
    QVERIFY2(page > 5, qPrintable(QString::number(page)));
    press(Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(edit->textCursor().blockNumber(), 0);
    type(QStringLiteral("i"));
    press(Qt::Key_PageDown);
    QCOMPARE(edit->textCursor().blockNumber(), page);
    press(Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(edit->textCursor().blockNumber(), 0);
}

void VimEngineTests::shiftInsertPastesOverSelection()
{
    QClipboard *clip = QGuiApplication::clipboard();
    start(QStringLiteral("|alpha beta gamma"));
    type(QStringLiteral("\"ayiw")); // register a: "alpha"
    clip->setText(QStringLiteral("NEW"));
    type(QStringLiteral("wviw"));
    press(Qt::Key_Insert, Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("alpha NEW gamma"));
    QVERIFY(!edit->vim->inVisualMode());
    // Again: the clipboard wasn't replaced by what was pasted over.
    type(QStringLiteral("wviw"));
    press(Qt::Key_Insert, Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("alpha NEW NEW"));
    type(QStringLiteral("0\"aP"));
    QCOMPARE(edit->toPlainText(), QStringLiteral("alphaalpha NEW NEW"));
    // Linewise, and Ctrl+Shift+V.
    start(QStringLiteral("one\n|two\nthree"));
    clip->setText(QStringLiteral("TWO\n"));
    type(QStringLiteral("V"));
    press(Qt::Key_Insert, Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("one\nTWO\nthree"));
    start(QStringLiteral("left |right"));
    clip->setText(QStringLiteral("X"));
    type(QStringLiteral("viw"));
    press(Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("left X"));
}

void VimEngineTests::shiftInsertInNormalAndInsertMode()
{
    QGuiApplication::clipboard()->setText(QStringLiteral("Z"));
    start(QStringLiteral("|abc"));
    press(Qt::Key_Insert, Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("Zabc"));
    type(QStringLiteral("A"));
    press(Qt::Key_Insert, Qt::ShiftModifier);
    QCOMPARE(edit->toPlainText(), QStringLiteral("ZabcZ"));
}

void VimEngineTests::ctrlInsertCopies()
{
    start(QStringLiteral("|copy me"));
    type(QStringLiteral("viw"));
    press(Qt::Key_Insert, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("copy"));
    QCOMPARE(edit->toPlainText(), QStringLiteral("copy me"));
}

void VimEngineTests::mappings()
{
    start(QStringLiteral("|one\ntwo"));
    type(QStringLiteral(":nnoremap Q dd<CR>"));
    QTest::keyClick(edit.get(), 'Q');
    QCOMPARE(edit->toPlainText(), QStringLiteral("two"));
    // Modified arrow keys can be mapped by name.
    type(QStringLiteral(":nnoremap <C-Right> $<CR>"));
    press(Qt::Key_Right, Qt::ControlModifier);
    QCOMPARE(state(), QStringLiteral("tw|o"));
}

void VimEngineTests::claimsShortcuts()
{
    start(QStringLiteral("|x"));
    QKeyEvent ctrlR(QEvent::ShortcutOverride, Qt::Key_R, Qt::ControlModifier);
    QVERIFY(edit->vim->wantsShortcut(&ctrlR)); // redo, not an app shortcut
    QKeyEvent ctrlK(QEvent::ShortcutOverride, Qt::Key_K, Qt::ControlModifier);
    QVERIFY(!edit->vim->wantsShortcut(&ctrlK));
    edit->vim->setEnabled(false);
    QVERIFY(!edit->vim->wantsShortcut(&ctrlR));
}

QTEST_MAIN(VimEngineTests)
#include "VimEngineTests.moc"
