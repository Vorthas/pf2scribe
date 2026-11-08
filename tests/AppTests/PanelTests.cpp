// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The panels (file tree | editor | contents | preview) keep shares of the
// window's width: the defaults (6.75%, 50.5%, 9.25%, 33.5%) at any width, a
// hidden panel's share going to the others, and a dragged layout saved and
// restored.

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"

#include <QMouseEvent>
#include <QSplitter>

class PanelTests : public QObject
{
    Q_OBJECT

    static QSplitter *splitter(MainWindow &w) { return static_cast<QSplitter *>(w.centralWidget()); }
    // Each panel's share of the splitter's width, in percent.
    static QList<double> shares(MainWindow &w)
    {
        QList<double> out;
        for (const int size : splitter(w)->sizes())
        {
            out << 100.0 * size / splitter(w)->width();
        }
        return out;
    }
    static void close(MainWindow &w) { w.findChild<CodeEditor *>()->document()->setModified(false); }
    static void resize(MainWindow &w, int width)
    {
        w.resize(width, 900);
        apptest::settle(100);
    }
    // Drags the handle before panel `index` by `dx` pixels.
    static void drag(MainWindow &w, int index, int dx)
    {
        QWidget *handle = splitter(w)->handle(index);
        const QPoint from = handle->rect().center();
        const QPoint to = from + QPoint(dx, 0);
        QTest::mousePress(handle, Qt::LeftButton, {}, from);
        QMouseEvent move(QEvent::MouseMove, QPointF(to), handle->mapToGlobal(QPointF(to)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(handle, &move);
        QTest::mouseRelease(handle, Qt::LeftButton, {}, to);
        apptest::settle();
    }
    static void near(double got, double want, const char *what)
    {
        QVERIFY2(std::abs(got - want) < 0.75,
                 qPrintable(QStringLiteral("%1: %2% (want about %3%)")
                                .arg(QString::fromLatin1(what)).arg(got, 0, 'f', 2).arg(want)));
    }

    private slots:
    void initTestCase() { apptest::useTestSettings("PanelTests"); }
    void init() { QSettings().clear(); }
    void cleanupTestCase() { QSettings().clear(); }

    void defaultSharesAtAnyWidth();
    void hiddenPanelShareGoesToOthers();
    void draggedLayoutSavedAndRestored();
};

void PanelTests::defaultSharesAtAnyWidth()
{
    auto w = apptest::openWindow();
    for (const int width : {2560, 1920})
    {
        resize(*w, width);
        const QList<double> s = shares(*w);
        near(s[0], 6.75, "file tree");
        near(s[1], 50.5, "editor");
        near(s[2], 9.25, "contents");
        near(s[3], 33.5, "preview");
    }
    close(*w);
}

void PanelTests::hiddenPanelShareGoesToOthers()
{
    auto w = apptest::openWindow();
    resize(*w, 2560);
    QAction *contents = apptest::action(w.get(), QStringLiteral("Contents"));
    QVERIFY(contents && contents->isChecked());
    const QList<double> before = shares(*w);
    contents->setChecked(false);
    apptest::settle();
    QList<double> s = shares(*w);
    QCOMPARE(splitter(*w)->sizes().at(2), 0);
    // Tree : editor : preview keep their proportions.
    near(s[1] / s[3] * 33.5, before[1] / before[3] * 33.5, "editor against preview");
    contents->setChecked(true);
    apptest::settle();
    s = shares(*w);
    near(s[2], 9.25, "contents back");
    close(*w);
}

void PanelTests::draggedLayoutSavedAndRestored()
{
    QList<double> dragged;
    {
        auto w = apptest::openWindow();
        resize(*w, 2560);
        drag(*w, 3, 300); // the preview's handle, 300 px right
        dragged = shares(*w);
        QVERIFY2(dragged[2] > 15, qPrintable(QString::number(dragged[2]))); // contents grew
        QVERIFY(QSettings().contains(QStringLiteral("window/panelShares")));
        resize(*w, 1920); // the dragged proportions hold
        const QList<double> s = shares(*w);
        for (int i = 0; i < 4; ++i)
        {
            near(s[i], dragged[i], "after resizing");
        }
        close(*w);
    }
    auto again = apptest::openWindow();
    resize(*again, 2560);
    const QList<double> s = shares(*again);
    for (int i = 0; i < 4; ++i)
    {
        near(s[i], dragged[i], "on the next start");
    }
    close(*again);
}

QTEST_MAIN(PanelTests)
#include "PanelTests.moc"
