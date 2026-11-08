// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Settings saved under the program's earlier name ("PF2eScribeNative",
// "Pathfinder 2e Scribe (Native)") are copied once, the first time it runs
// with no settings of its own; the old file is left alone. Both files live
// under the XDG_CONFIG_HOME ctest sets.

#include "SettingsMigration.h"

#include <QCoreApplication>
#include <QSettings>
#include <QtTest>

class SettingsMigrationTests : public QObject
{
    Q_OBJECT

    // The old settings file (QSettings can't be copied, so opened each time).
    static void setOld(const QString &key, const QVariant &value)
    {
        QSettings old(QStringLiteral("PF2eScribeNative"),
                      QStringLiteral("Pathfinder 2e Scribe (Native)"));
        old.setValue(key, value);
    }
    static bool oldContains(const QString &key)
    {
        const QSettings old(QStringLiteral("PF2eScribeNative"),
                            QStringLiteral("Pathfinder 2e Scribe (Native)"));
        return old.contains(key);
    }
    static void clearOld()
    {
        QSettings old(QStringLiteral("PF2eScribeNative"),
                      QStringLiteral("Pathfinder 2e Scribe (Native)"));
        old.clear();
    }

    private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("PF2eScribeNativeTest"));
        QCoreApplication::setApplicationName(QStringLiteral("SettingsMigrationTests"));
    }
    void init()
    {
        QSettings().clear();
        clearOld();
    }
    void cleanupTestCase()
    {
        QSettings().clear();
        clearOld();
    }

    void copiesOldSettingsOnce();
    void keepsExistingSettings();
    void nothingToCopy();
};

void SettingsMigrationTests::copiesOldSettingsOnce()
{
    setOld(QStringLiteral("options/vimMotions"), true);
    setOld(QStringLiteral("fileTree/folder"), QStringLiteral("/somewhere"));
    migrateSettings();
    QSettings now;
    QCOMPARE(now.value(QStringLiteral("options/vimMotions")).toBool(), true);
    QCOMPARE(now.value(QStringLiteral("fileTree/folder")).toString(), QStringLiteral("/somewhere"));
    QVERIFY(oldContains(QStringLiteral("options/vimMotions"))); // left in place

    // Only once: later changes to the old file aren't copied again.
    setOld(QStringLiteral("options/vimMotions"), false);
    migrateSettings();
    QCOMPARE(QSettings().value(QStringLiteral("options/vimMotions")).toBool(), true);
}

void SettingsMigrationTests::keepsExistingSettings()
{
    QSettings().setValue(QStringLiteral("options/vimMotions"), false);
    setOld(QStringLiteral("options/vimMotions"), true);
    setOld(QStringLiteral("themes/name"), QStringLiteral("remaster"));
    migrateSettings();
    QCOMPARE(QSettings().value(QStringLiteral("options/vimMotions")).toBool(), false);
    QVERIFY(!QSettings().contains(QStringLiteral("themes/name")));
}

void SettingsMigrationTests::nothingToCopy()
{
    migrateSettings();
    QVERIFY(QSettings().allKeys().isEmpty());
}

QTEST_MAIN(SettingsMigrationTests)
#include "SettingsMigrationTests.moc"
