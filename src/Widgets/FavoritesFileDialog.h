// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#pragma once

#include <QFileDialog>
#include <QList>
#include <QStringList>
#include <QUrl>

class QListView;
class QMenu;
class QPushButton;

// Qt's own file dialog (never the desktop's) for the app's own files,
// with the user's favorite folders in its sidebar: Computer and Home at the
// top, a separator, then the favorites in the user's order (planned with the
// user 2026-12-10). Shared by pf2monster and pf2scribe: both copies stay the
// same (tools/renderingDrift.sh). Add to Favorites, under the sidebar,
// adds the one folder selected in the file list, or else the folder shown
// (nothing, a file, or several selected). Right-click a favorite to remove
// it; drag favorites to reorder them, or a folder from the file list to add
// it. Computer and Home stay first: nothing can be dropped on or above them.
// Every change is saved at once.
// A favorite that isn't there now is greyed out and can't be clicked, but
// stays and can be removed.
//
// The favorites are the app's own list. Qt keeps the sidebar of every Qt
// app's file dialog in ~/.config/QtProject.conf and writes it when a dialog
// closes; this dialog puts Qt's own sidebar back first, so the favorites
// never show up in other apps.
class FavoritesFileDialog : public QFileDialog
{
    Q_OBJECT

public:
    FavoritesFileDialog(QWidget* parent, const QString& caption, const QString& directory,
                        const QString& filter = QString());
    ~FavoritesFileDialog() override;

    // The saved favorites (folder paths), in order.
    static QStringList favorites();
    static void setFavorites(const QStringList& folders);

    // As QFileDialog's static functions of the same purpose; empty if
    // cancelled.
    static QString openFile(QWidget* parent, const QString& caption, const QString& directory,
                            const QString& filter);
    static QStringList openFiles(QWidget* parent, const QString& caption, const QString& directory,
                                 const QString& filter);
    static QString saveFile(QWidget* parent, const QString& caption, const QString& directory,
                            const QString& filter);
    static QString existingFolder(QWidget* parent, const QString& caption, const QString& directory);

    // The sidebar's first rows, above the favorites: Computer and Home.
    static constexpr int kPinnedRows = 2;

    // The folder Add to Favorites would add now.
    QString folderToAdd() const;
    // The right-click menu for the sidebar at `pos` (in its viewport), or
    // null for Computer, Home or no row. The caller owns it.
    QMenu* sidebarMenu(const QPoint& pos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void showFavorites();
    void markMissing();
    // Saves what the sidebar shows after a drop, putting Computer and Home
    // back first if they moved.
    void takeSidebarChanges();
    void removeFavorite(const QString& folder);
    void addFavorite();
    void updateAddButton();

    QListView* sidebar_ = nullptr;
    QPushButton* addButton_ = nullptr;
    bool takePending_ = false; // takeSidebarChanges() is queued
    // What Qt's own settings had in the sidebar, put back before closing.
    QList<QUrl> qtSidebar_;
};
