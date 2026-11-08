// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#include "SettingsMigration.h"

#include <QSettings>

void migrateSettings()
{
    QSettings settings;
    if (!settings.allKeys().isEmpty())
    {
        return;
    }
    const QSettings old(QStringLiteral("PF2eScribeNative"),
                        QStringLiteral("Pathfinder 2e Scribe (Native)"));
    for (const QString &key : old.allKeys())
    {
        settings.setValue(key, old.value(key));
    }
}
