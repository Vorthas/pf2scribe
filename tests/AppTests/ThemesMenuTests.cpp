// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The Themes menu: between View and Options, the three themes in order, only
// one checked, the choice saved and restored, and the old Options > Remaster
// Colors setting carried over once.

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"

class ThemesMenuTests : public QObject
{
    Q_OBJECT

    static QString checkedTheme(MainWindow &w)
    {
        for (QAction *a : apptest::menu(&w, QStringLiteral("Themes"))->actions())
        {
            if (a->isChecked())
            {
                return a->text();
            }
        }
        return {};
    }
    static void close(MainWindow &w) { w.findChild<CodeEditor *>()->document()->setModified(false); }

    private slots:
    void initTestCase() { apptest::useTestSettings("ThemesMenuTests"); }
    void init() { QSettings().clear(); }
    void cleanupTestCase() { QSettings().clear(); }

    void menuPlaceAndOrder();
    void oneCheckedAndSaved();
    void oldRemasterSettingMigrates();
    void unknownOrNoSettingIsPathfinder();
};

void ThemesMenuTests::menuPlaceAndOrder()
{
    auto w = apptest::openWindow();
    QStringList titles;
    for (QAction *a : w->menuBar()->actions())
    {
        titles << a->text().remove(QLatin1Char('&'));
    }
    QCOMPARE(titles.indexOf(QStringLiteral("Themes")), titles.indexOf(QStringLiteral("View")) + 1);
    QCOMPARE(titles.indexOf(QStringLiteral("Options")), titles.indexOf(QStringLiteral("Themes")) + 1);
    QStringList names;
    for (QAction *a : apptest::menu(w.get(), QStringLiteral("Themes"))->actions())
    {
        names << a->text();
    }
    QCOMPARE(names, (QStringList{QStringLiteral("Pathfinder 2e theme"),
                                 QStringLiteral("Pathfinder 2e Remaster theme"),
                                 QStringLiteral("Starfinder 2e theme")}));
    for (QAction *a : apptest::menu(w.get(), QStringLiteral("Options"))->actions())
    {
        QVERIFY2(!a->text().contains(QStringLiteral("Remaster")), "Remaster Colors left in Options");
    }
    close(*w);
}

void ThemesMenuTests::oneCheckedAndSaved()
{
    {
        auto w = apptest::openWindow();
        apptest::menu(w.get(), QStringLiteral("Themes"))->actions().at(2)->trigger();
        int checked = 0;
        for (QAction *a : apptest::menu(w.get(), QStringLiteral("Themes"))->actions())
        {
            checked += a->isChecked();
        }
        QCOMPARE(checked, 1);
        QCOMPARE(checkedTheme(*w), QStringLiteral("Starfinder 2e theme"));
        QCOMPARE(QSettings().value(QStringLiteral("themes/name")).toString(), QStringLiteral("starfinder"));
        close(*w);
    }
    auto again = apptest::openWindow();
    QCOMPARE(checkedTheme(*again), QStringLiteral("Starfinder 2e theme"));
    close(*again);
}

void ThemesMenuTests::oldRemasterSettingMigrates()
{
    QSettings().setValue(QStringLiteral("options/remasterColors"), true);
    auto w = apptest::openWindow();
    QCOMPARE(checkedTheme(*w), QStringLiteral("Pathfinder 2e Remaster theme"));
    QCOMPARE(QSettings().value(QStringLiteral("themes/name")).toString(), QStringLiteral("remaster"));
    QVERIFY(!QSettings().contains(QStringLiteral("options/remasterColors")));
    close(*w);
}

void ThemesMenuTests::unknownOrNoSettingIsPathfinder()
{
    {
        auto w = apptest::openWindow();
        QCOMPARE(checkedTheme(*w), QStringLiteral("Pathfinder 2e theme"));
        close(*w);
    }
    QSettings().setValue(QStringLiteral("themes/name"), QStringLiteral("nonsense"));
    auto w = apptest::openWindow();
    QCOMPARE(checkedTheme(*w), QStringLiteral("Pathfinder 2e theme"));
    close(*w);
}

QTEST_MAIN(ThemesMenuTests)
#include "ThemesMenuTests.moc"
