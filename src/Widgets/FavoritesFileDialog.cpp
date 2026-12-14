// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

#include "Widgets/FavoritesFileDialog.h"

#include <QDir>
#include <QDropEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
    constexpr const char* kFavoritesKey = "dialogs/favoriteFolders";

    // One spelling per folder, to compare them.
    QString folderKey(const QString& folder)
    {
        return QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    }

    // QUrlModel's role for a row's folder (Qt's private qsidebar_p.h).
    constexpr int kUrlRole = Qt::UserRole + 1;

    QUrl computerUrl()
    {
        return QUrl(QStringLiteral("file:"));
    }

    // The sidebar's own delegate (Qt's: icons, greyed entries), with a line
    // under the pinned rows when favorites follow them.
    class SeparatorDelegate : public QStyledItemDelegate
    {
    public:
        SeparatorDelegate(QAbstractItemDelegate* inner, QObject* parent)
            : QStyledItemDelegate(parent), inner_(inner)
        {
        }

        static constexpr int kGap = 9; // pixels: the line and the space around it

        void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            if (!hasLineBelow(index))
            {
                inner_->paint(painter, option, index);
                return;
            }
            QStyleOptionViewItem row = option;
            row.rect.setBottom(option.rect.bottom() - kGap);
            inner_->paint(painter, row, index);
            const int y = option.rect.bottom() - kGap / 2;
            painter->save();
            painter->setPen(option.palette.color(QPalette::Mid));
            painter->drawLine(option.rect.left() + 4, y, option.rect.right() - 4, y);
            painter->restore();
        }

        QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            QSize size = inner_->sizeHint(option, index);
            if (hasLineBelow(index))
            {
                size.rheight() += kGap;
            }
            return size;
        }

    private:
        static bool hasLineBelow(const QModelIndex& index)
        {
            return index.row() == FavoritesFileDialog::kPinnedRows - 1 &&
                   index.model()->rowCount() > FavoritesFileDialog::kPinnedRows;
        }

        QAbstractItemDelegate* inner_; // the sidebar's, owned by it
    };
} // namespace

FavoritesFileDialog::FavoritesFileDialog(QWidget* parent, const QString& caption, const QString& directory,
                                         const QString& filter)
    : QFileDialog(parent, caption, directory, filter)
{
    setOption(QFileDialog::DontUseNativeDialog);
    qtSidebar_ = sidebarUrls(); // from Qt's settings, read by the constructor
    sidebar_ = findChild<QListView*>(QStringLiteral("sidebar"));
    showFavorites();
    if (!sidebar_)
    {
        return; // not Qt's dialog as this class knows it: no favorites to manage
    }
    sidebar_->setUniformItemSizes(false); // the row above the line is taller
    sidebar_->setItemDelegate(new SeparatorDelegate(sidebar_->itemDelegate(), sidebar_));
    sidebar_->viewport()->installEventFilter(this);
    // Our menu instead of Qt's (which removes Computer and Home too).
    disconnect(sidebar_, &QWidget::customContextMenuRequested, nullptr, nullptr);
    sidebar_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(sidebar_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos)
            {
                if (QMenu* menu = sidebarMenu(pos))
                {
                    menu->setAttribute(Qt::WA_DeleteOnClose);
                    menu->popup(sidebar_->viewport()->mapToGlobal(pos));
                }
            });
    // A drop moves rows (removed, then inserted): take the result once
    // Qt is done. (Rows removed alone: nothing does that now that Qt's
    // menu is gone; taken too, in case Qt adds a way.)
    const auto takeLater = [this]
    {
        if (!takePending_)
        {
            takePending_ = true;
            QTimer::singleShot(0, this, &FavoritesFileDialog::takeSidebarChanges);
        }
    };
    connect(sidebar_->model(), &QAbstractItemModel::rowsInserted, this, takeLater);
    connect(sidebar_->model(), &QAbstractItemModel::rowsRemoved, this, takeLater);
    connect(sidebar_->model(), &QAbstractItemModel::rowsMoved, this, takeLater);

    // The button goes under the sidebar: both in one column, where the
    // sidebar was in Qt's splitter.
    addButton_ = new QPushButton(tr("Add to Favorites"));
    addButton_->setObjectName(QStringLiteral("addFavoriteButton"));
    addButton_->setAutoDefault(false); // Enter still chooses the file
    connect(addButton_, &QPushButton::clicked, this, &FavoritesFileDialog::addFavorite);
    if (auto* splitter = qobject_cast<QSplitter*>(sidebar_->parentWidget()))
    {
        const QList<int> sizes = splitter->sizes();
        auto* column = new QWidget;
        column->setObjectName(QStringLiteral("favoritesColumn"));
        splitter->insertWidget(splitter->indexOf(sidebar_), column);
        auto* layout = new QVBoxLayout(column);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(sidebar_);
        layout->addWidget(addButton_);
        splitter->setSizes(sizes);
    }

    if (auto* list = findChild<QListView*>(QStringLiteral("listView")); list && list->selectionModel())
    {
        // The detail view shares the list view's selection.
        connect(list->selectionModel(), &QItemSelectionModel::selectionChanged, this,
                &FavoritesFileDialog::updateAddButton);
        // Every way to another folder (Back, Forward, and the sidebar too,
        // which don't emit directoryEntered) sets the file model's root.
        if (auto* files = qobject_cast<QFileSystemModel*>(list->model()))
        {
            connect(files, &QFileSystemModel::rootPathChanged, this, &FavoritesFileDialog::updateAddButton);
        }
    }
    updateAddButton();
}

// Computer, Home, then the favorites.
void FavoritesFileDialog::showFavorites()
{
    QList<QUrl> urls{ computerUrl(), QUrl::fromLocalFile(QDir::homePath()) };
    for (const QString& folder : favorites())
    {
        urls << QUrl::fromLocalFile(folder);
    }
    setSidebarUrls(urls); // takeSidebarChanges() then finds nothing to do
    markMissing();
}

// A favorite whose folder isn't there now (a drive not mounted, a folder
// renamed): greyed out and not clickable, but kept, and removable from its
// right-click menu. Looked at each time the sidebar is filled, so it's back
// to normal in the next dialog once the folder is there again.
void FavoritesFileDialog::markMissing()
{
    auto* model = sidebar_ ? qobject_cast<QStandardItemModel*>(sidebar_->model()) : nullptr;
    if (!model)
    {
        return;
    }
    for (int row = kPinnedRows; row < model->rowCount(); ++row)
    {
        QStandardItem* item = model->item(row);
        const QString folder = item->data(kUrlRole).toUrl().toLocalFile();
        if (!QFileInfo(folder).isDir())
        {
            item->setEnabled(false); // greyed out (Qt's sidebar also notices, once loaded)
            item->setToolTip(tr("%1 (not found)").arg(QDir::toNativeSeparators(folder)));
        }
    }
}

void FavoritesFileDialog::takeSidebarChanges()
{
    takePending_ = false;
    const QList<QUrl> urls = sidebarUrls();
    const QString home = folderKey(QDir::homePath());
    QStringList folders;
    for (const QUrl& url : urls)
    {
        if (url == computerUrl() || !url.isLocalFile())
        {
            continue;
        }
        const QString folder = folderKey(url.toLocalFile());
        if (folder != home && !folders.contains(folder))
        {
            folders << folder;
        }
    }
    const bool pinned = urls.size() == kPinnedRows + folders.size() && urls.value(0) == computerUrl() &&
                        urls.value(1).isLocalFile() && folderKey(urls.value(1).toLocalFile()) == home;
    QStringList saved;
    for (const QString& favorite : favorites())
    {
        saved << folderKey(favorite);
    }
    if (folders != saved)
    {
        setFavorites(folders);
    }
    if (!pinned)
    {
        showFavorites();
    }
    updateAddButton();
}

void FavoritesFileDialog::removeFavorite(const QString& folder)
{
    QStringList list = favorites();
    list.removeIf([&](const QString& favorite)
                  {
                      return folderKey(favorite) == folderKey(folder);
                  });
    setFavorites(list);
    showFavorites();
    updateAddButton();
}

QMenu* FavoritesFileDialog::sidebarMenu(const QPoint& pos)
{
    const QModelIndex index = sidebar_ ? sidebar_->indexAt(pos) : QModelIndex();
    if (!index.isValid() || index.row() < kPinnedRows)
    {
        return nullptr;
    }
    const QString folder = sidebarUrls().value(index.row()).toLocalFile();
    auto* menu = new QMenu(this);
    menu->addAction(tr("Remove from Favorites"), this, [this, folder]
                    {
                        removeFavorite(folder);
                    });
    return menu;
}

// Drags and drops in the sidebar: nothing on or above Computer and Home.
bool FavoritesFileDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (sidebar_ && watched == sidebar_->viewport() &&
        (event->type() == QEvent::DragMove || event->type() == QEvent::Drop))
    {
        auto* drop = static_cast<QDropEvent*>(event);
        const QModelIndex index = sidebar_->indexAt(drop->position().toPoint());
        if (index.isValid() && index.row() < kPinnedRows)
        {
            drop->ignore();
            return true;
        }
    }
    return QFileDialog::eventFilter(watched, event);
}

QString FavoritesFileDialog::folderToAdd() const
{
    if (auto* list = findChild<QListView*>(QStringLiteral("listView")); list && list->selectionModel())
    {
        const QModelIndexList rows = list->selectionModel()->selectedRows();
        if (rows.size() == 1)
        {
            // Only a folder in the list shown: after Back, Qt selects the
            // path typed to leave, which may be anywhere.
            const QFileInfo path(rows.first().data(QFileSystemModel::FilePathRole).toString());
            if (path.isDir() && folderKey(path.absolutePath()) == folderKey(directory().absolutePath()))
            {
                return folderKey(path.absoluteFilePath());
            }
        }
    }
    return folderKey(directory().absolutePath()); // nothing, a file, or several selected
}

void FavoritesFileDialog::updateAddButton()
{
    if (!addButton_)
    {
        return;
    }
    const QString folder = folderToAdd();
    QStringList inSidebar;
    for (const QString& favorite : favorites())
    {
        inSidebar << folderKey(favorite);
    }
    if (inSidebar.contains(folder))
    {
        addButton_->setEnabled(false);
        addButton_->setToolTip(tr("Already a favorite"));
    }
    else if (folder == folderKey(QDir::homePath()))
    {
        addButton_->setEnabled(false);
        addButton_->setToolTip(tr("Home is always in the sidebar"));
    }
    else
    {
        addButton_->setEnabled(true);
        addButton_->setToolTip(tr("Add %1 to the favorites").arg(QDir::toNativeSeparators(folder)));
    }
}

void FavoritesFileDialog::addFavorite()
{
    const QString folder = folderToAdd();
    QStringList list = favorites();
    for (const QString& favorite : list)
    {
        if (folderKey(favorite) == folder)
        {
            return;
        }
    }
    list << folder;
    setFavorites(list);
    showFavorites();
    updateAddButton();
}

FavoritesFileDialog::~FavoritesFileDialog()
{
    // Before QFileDialog's destructor writes the sidebar to Qt's settings.
    setSidebarUrls(qtSidebar_);
}

QStringList FavoritesFileDialog::favorites()
{
    return QSettings().value(QLatin1String(kFavoritesKey)).toStringList();
}

void FavoritesFileDialog::setFavorites(const QStringList& folders)
{
    QSettings().setValue(QLatin1String(kFavoritesKey), folders);
}

QString FavoritesFileDialog::openFile(QWidget* parent, const QString& caption, const QString& directory,
                                      const QString& filter)
{
    FavoritesFileDialog dialog(parent, caption, directory, filter);
    dialog.setFileMode(QFileDialog::ExistingFile);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString();
}

QStringList FavoritesFileDialog::openFiles(QWidget* parent, const QString& caption, const QString& directory,
                                           const QString& filter)
{
    FavoritesFileDialog dialog(parent, caption, directory, filter);
    dialog.setFileMode(QFileDialog::ExistingFiles);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles() : QStringList();
}

QString FavoritesFileDialog::saveFile(QWidget* parent, const QString& caption, const QString& directory,
                                      const QString& filter)
{
    FavoritesFileDialog dialog(parent, caption, directory, filter);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString();
}

QString FavoritesFileDialog::existingFolder(QWidget* parent, const QString& caption, const QString& directory)
{
    FavoritesFileDialog dialog(parent, caption, directory);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setOption(QFileDialog::ShowDirsOnly);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString();
}
