// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// Shared by the AppTests: opening the main window with clean settings and
// finding its actions.

#pragma once

#include "MainWindow.h"

#include <QAction>
#include <QCoreApplication>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QStatusBar>
#include <QtTest>

#include <memory>

namespace apptest
{
    // Settings go to the test's own organization, under the XDG_CONFIG_HOME
    // ctest sets.
    inline void useTestSettings(const char *name)
    {
        QCoreApplication::setOrganizationName(QStringLiteral("PF2eScribeNativeTest"));
        QCoreApplication::setApplicationName(QString::fromLatin1(name));
    }

    // A main window, shown, with the first render of its starter text done.
    inline std::unique_ptr<MainWindow> openWindow(int width = 1200, int height = 800)
    {
        auto window = std::make_unique<MainWindow>();
        window->resize(width, height);
        window->show();
        [[maybe_unused]] const bool shown = QTest::qWaitForWindowExposed(window.get());
        [[maybe_unused]] const bool rendered = QTest::qWaitFor(
            [&] { return window->statusBar()->currentMessage().contains(QStringLiteral("page")); },
            10000);
        return window;
    }

    // The action whose text (without "&") is `text`, e.g. "Paste".
    inline QAction *action(QWidget *window, const QString &text)
    {
        for (QAction *a : window->findChildren<QAction *>())
        {
            if (a->text().remove(QLatin1Char('&')) == text)
            {
                return a;
            }
        }
        return nullptr;
    }

    // The menu bar's menu titled `title` (without "&").
    inline QMenu *menu(QMainWindow *window, const QString &title)
    {
        for (QAction *a : window->menuBar()->actions())
        {
            if (a->text().remove(QLatin1Char('&')) == title)
            {
                return a->menu();
            }
        }
        return nullptr;
    }

    // Lets queued updates (action states, layouts) happen.
    inline void settle(int ms = 50) { QTest::qWait(ms); }
} // namespace apptest
