// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The file dialogs with favorite folders (Widgets/FavoritesFileDialog,
// shared with pf2monster), seen from the main window: Open, Open Folder and
// Save As are Qt's own dialog with Computer, Home and the favorites in the
// sidebar; the exports aren't. The dialog itself is tested in
// tests/WidgetTests/FavoritesFileDialogTests.

#include "AppTestHelpers.h"

#include "Editor/CodeEditor.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QTimer>

#include <memory>

namespace
{
    // What the next file dialog was like when it showed; it is then
    // cancelled.
    struct Seen
    {
        bool shown = false;
        QString title;
        QList<QUrl> sidebar;
        bool qtsOwn = false;
    };

    std::shared_ptr<Seen> cancelNextDialog()
    {
        auto seen = std::make_shared<Seen>();
        auto *timer = new QTimer;
        timer->setInterval(20);
        QObject::connect(timer, &QTimer::timeout, timer, [timer, seen] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog)
            {
                return;
            }
            timer->deleteLater();
            seen->shown = true;
            seen->title = dialog->windowTitle();
            seen->sidebar = dialog->sidebarUrls();
            seen->qtsOwn = dialog->testOption(QFileDialog::DontUseNativeDialog);
            dialog->reject();
        });
        timer->start();
        return seen;
    }
} // namespace

class FileDialogFlowTests : public QObject
{
    Q_OBJECT

    QString favoriteA;
    QString favoriteB;

private slots:
    void initTestCase()
    {
        apptest::useTestSettings("FileDialogFlowTests");
        const QString home = QDir::homePath();
        QVERIFY2(home.contains(QStringLiteral("AppTests")), qPrintable(home));
        favoriteA = QDir(home).filePath(QStringLiteral("favoriteA"));
        favoriteB = QDir(home).filePath(QStringLiteral("favoriteB"));
        QVERIFY(QDir().mkpath(favoriteA));
        QVERIFY(QDir().mkpath(favoriteB));
    }
    void init()
    {
        QSettings().clear();
        // Qt's own file dialog settings (QtProject.conf, in the scratch
        // XDG_CONFIG_HOME): start without a sidebar left there.
        QSettings(QSettings::UserScope, QStringLiteral("QtProject")).remove(QStringLiteral("FileDialog/shortcuts"));
    }
    void cleanupTestCase() { QSettings().clear(); }

    void everyDialogShowsTheFavorites();
};

void FileDialogFlowTests::everyDialogShowsTheFavorites()
{
    QSettings().setValue(QStringLiteral("dialogs/favoriteFolders"), QStringList{favoriteA, favoriteB});
    const QList<QUrl> sidebar{QUrl(QStringLiteral("file:")), QUrl::fromLocalFile(QDir::homePath()),
                              QUrl::fromLocalFile(favoriteA), QUrl::fromLocalFile(favoriteB)};
    auto window = apptest::openWindow();
    auto *editor = window->findChild<CodeEditor *>();
    QVERIFY(editor);
    editor->document()->setModified(false); // Open asks nothing first

    const QList<QPair<QString, QString>> dialogs{{QStringLiteral("Open..."), QStringLiteral("Open")},
                                                 {QStringLiteral("Open Folder..."), QStringLiteral("Open Folder")},
                                                 {QStringLiteral("Save As..."), QStringLiteral("Save As")}};
    for (const auto &[menu, title] : dialogs)
    {
        QAction *a = apptest::action(window.get(), menu);
        QVERIFY2(a, qPrintable(menu));
        const auto seen = cancelNextDialog();
        a->trigger();
        QVERIFY2(seen->shown, qPrintable(menu));
        QCOMPARE(seen->title, title);
        QCOMPARE(seen->sidebar, sidebar);
        QVERIFY2(seen->qtsOwn, qPrintable(menu));
    }

    QAction *exportPdf = apptest::action(window.get(), QStringLiteral("Export PDF..."));
    QVERIFY(exportPdf);
    const auto exported = cancelNextDialog();
    exportPdf->trigger();
    QVERIFY(exported->shown);
    QVERIFY(!exported->sidebar.contains(QUrl::fromLocalFile(favoriteA)));
}

QTEST_MAIN(FileDialogFlowTests)
#include "FileDialogFlowTests.moc"
