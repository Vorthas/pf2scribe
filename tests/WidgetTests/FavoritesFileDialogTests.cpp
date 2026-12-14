// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Vorthas

// The file dialog with favorite folders (Widgets/FavoritesFileDialog): the
// saved list, the sidebar (Computer, Home, a separator, the favorites), Qt's
// own dialog always, and Qt's shared sidebar settings left as they were.

#include "Widgets/FavoritesFileDialog.h"

#include <QAbstractItemDelegate>
#include <QDir>
#include <QFile>
#include <QFileSystemModel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QToolButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

namespace
{
    // Qt's own settings for every Qt app's file dialog (QtProject.conf).
    QVariant qtShortcuts()
    {
        return QSettings(QSettings::UserScope, QStringLiteral("QtProject")).value(QStringLiteral("FileDialog/shortcuts"));
    }
    void setQtShortcuts(const QVariant &value)
    {
        QSettings settings(QSettings::UserScope, QStringLiteral("QtProject"));
        if (value.isValid())
        {
            settings.setValue(QStringLiteral("FileDialog/shortcuts"), value);
        }
        else
        {
            settings.remove(QStringLiteral("FileDialog/shortcuts"));
        }
    }

    QListView *sidebar(QFileDialog &dialog)
    {
        return dialog.findChild<QListView *>(QStringLiteral("sidebar"));
    }

    QPushButton *addButton(QFileDialog &dialog)
    {
        return dialog.findChild<QPushButton *>(QStringLiteral("addFavoriteButton"));
    }

    QStringList selected(QFileDialog &dialog)
    {
        QStringList paths;
        auto *list = dialog.findChild<QListView *>(QStringLiteral("listView"));
        for (const QModelIndex &row : list->selectionModel()->selectedRows())
        {
            paths << row.data(Qt::UserRole + 1).toString(); // QFileSystemModel::FilePathRole
        }
        return paths;
    }

    // Clicks `path` in the dialog's file list, as a user would.
    bool clickInList(QFileDialog &dialog, const QString &path)
    {
        auto *list = dialog.findChild<QListView *>(QStringLiteral("listView"));
        auto *files = list ? qobject_cast<QFileSystemModel *>(list->model()) : nullptr;
        if (!files)
        {
            return false;
        }
        QModelIndex index;
        if (!QTest::qWaitFor([&] {
                index = files->index(path);
                return index.isValid() && !list->visualRect(index).isEmpty();
            }))
        {
            return false;
        }
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(index).center());
        return true;
    }

    // Goes into `folder` as a user would: its path typed in the name box.
    void enter(QFileDialog &dialog, const QString &folder)
    {
        auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        name->setText(folder);
        QMetaObject::invokeMethod(&dialog, "accept");
    }

    // Drags `urls` over the sidebar and drops them at `pos` (in its
    // viewport), as Qt's drag and drop would; whether the drop was taken.
    bool drop(QListView *view, const QList<QUrl> &urls, const QPoint &pos)
    {
        QMimeData data;
        data.setUrls(urls);
        const Qt::DropActions actions = Qt::CopyAction | Qt::MoveAction;
        QDragEnterEvent enter(QPointF(pos), actions, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &enter);
        QDragMoveEvent move(QPointF(pos), actions, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &move);
        if (!move.isAccepted())
        {
            QDragLeaveEvent leave;
            QApplication::sendEvent(view->viewport(), &leave);
            return false;
        }
        QDropEvent dropped(QPointF(pos), actions, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &dropped);
        return dropped.isAccepted();
    }

    // Whether dragging `urls` over `pos` shows that they can be dropped there.
    bool dragOverTaken(QListView *view, const QList<QUrl> &urls, const QPoint &pos)
    {
        QMimeData data;
        data.setUrls(urls);
        const Qt::DropActions actions = Qt::CopyAction | Qt::MoveAction;
        QDragEnterEvent enter(QPointF(pos), actions, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &enter);
        QDragMoveEvent move(QPointF(pos), actions, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &move);
        QDragLeaveEvent leave;
        QApplication::sendEvent(view->viewport(), &leave);
        return move.isAccepted();
    }

    QRect rowRect(QListView *view, int row)
    {
        return view->visualRect(view->model()->index(row, 0));
    }

    QList<QUrl> pinnedAnd(const QStringList &folders)
    {
        QList<QUrl> urls{QUrl(QStringLiteral("file:")), QUrl::fromLocalFile(QDir::homePath())};
        for (const QString &folder : folders)
        {
            urls << QUrl::fromLocalFile(folder);
        }
        return urls;
    }

    int rowHeight(QListView *view, int row)
    {
        QStyleOptionViewItem option;
        option.initFrom(view);
        return view->itemDelegate()->sizeHint(option, view->model()->index(row, 0)).height();
    }
} // namespace

class FavoritesFileDialogTests : public QObject
{
    Q_OBJECT

    QTemporaryDir scratch;
    QString a;
    QString b;

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("PF2eScribeNativeTest"));
        QCoreApplication::setApplicationName(QStringLiteral("FavoritesFileDialogTests"));
        // ctest points XDG_CONFIG_HOME into the build directory.
        QVERIFY2(qEnvironmentVariable("XDG_CONFIG_HOME").contains(QStringLiteral("WidgetTests")),
                 qPrintable(qEnvironmentVariable("XDG_CONFIG_HOME")));
        QVERIFY(scratch.isValid());
        a = scratch.filePath(QStringLiteral("Alpha"));
        b = scratch.filePath(QStringLiteral("Beta"));
        QVERIFY(QDir().mkpath(a));
        QVERIFY(QDir().mkpath(b));
    }
    void init()
    {
        QSettings().clear();
        setQtShortcuts(QVariant());
    }
    void cleanupTestCase() { QSettings().clear(); }

    void favoritesKeepTheirOrder();
    void sidebarPinsComputerAndHome();
    void alwaysQtsOwnDialog();
    void separatorOnlyBeforeFavorites();
    void qtSettingsKeepTheirSidebar_data();
    void qtSettingsKeepTheirSidebar();
    void addButtonUnderTheSidebar();
    void addsTheShownFolder();
    void addsTheSelectedFolder();
    void aSelectedFileCountsAsNothing();
    void homeIsAlwaysThere();
    void followsTheFolderWithNothingSelected();
    void menuOnlyOnFavorites();
    void rightClickShowsOurMenu();
    void dragToReorder();
    void nothingDropsOnOrAboveThePinned();
    void dropAFolderFromTheList();
    void homeDroppedStaysPinned();
    void pinnedComeBack();
    void missingIsGreyedAndKept();
    void missingCantBeClicked();
    void missingCanBeRemoved();
    void missingComesBack();
};

void FavoritesFileDialogTests::favoritesKeepTheirOrder()
{
    QCOMPARE(FavoritesFileDialog::favorites(), QStringList());
    FavoritesFileDialog::setFavorites({b, a});
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{b, a}));
}

void FavoritesFileDialogTests::sidebarPinsComputerAndHome()
{
    setQtShortcuts(QStringList{QUrl::fromLocalFile(a).toString()}); // another app's sidebar
    FavoritesFileDialog::setFavorites({b, a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    QCOMPARE(dialog.sidebarUrls(),
             (QList<QUrl>{QUrl(QStringLiteral("file:")), QUrl::fromLocalFile(QDir::homePath()),
                          QUrl::fromLocalFile(b), QUrl::fromLocalFile(a)}));
    QCOMPARE(FavoritesFileDialog::kPinnedRows, 2);
}

void FavoritesFileDialogTests::alwaysQtsOwnDialog()
{
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    QVERIFY(dialog.testOption(QFileDialog::DontUseNativeDialog));
    QVERIFY(sidebar(dialog));
}

void FavoritesFileDialogTests::separatorOnlyBeforeFavorites()
{
    {
        FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
        QListView *view = sidebar(dialog);
        QVERIFY(view);
        QCOMPARE(view->model()->rowCount(), 2);
        QCOMPARE(rowHeight(view, 1), rowHeight(view, 0)); // no favorites: no line
    }
    FavoritesFileDialog::setFavorites({a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    QListView *view = sidebar(dialog);
    QVERIFY(view);
    QVERIFY(!view->uniformItemSizes());
    QVERIFY2(rowHeight(view, 1) > rowHeight(view, 0), "Home's row makes room for the line");
    QCOMPARE(rowHeight(view, 2), rowHeight(view, 0));
}

void FavoritesFileDialogTests::qtSettingsKeepTheirSidebar_data()
{
    QTest::addColumn<QVariant>("before");
    QTest::addColumn<bool>("accept");
    QTest::newRow("none, cancelled") << QVariant() << false;
    QTest::newRow("another app's, accepted")
        << QVariant(QStringList{QStringLiteral("file:"), QUrl::fromLocalFile(a).toString()}) << true;
}

void FavoritesFileDialogTests::qtSettingsKeepTheirSidebar()
{
    QFETCH(QVariant, before);
    QFETCH(bool, accept);
    setQtShortcuts(before);
    FavoritesFileDialog::setFavorites({b});
    bool showedFavorite = false;
    QTimer::singleShot(50, [&] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!dialog)
        {
            return; // the test fails below (no dialog: exec() never returned)
        }
        showedFavorite = dialog->sidebarUrls().contains(QUrl::fromLocalFile(b));
        if (accept)
        {
            dialog->setDirectory(b);
            QMetaObject::invokeMethod(dialog, "accept");
        }
        else
        {
            dialog->reject();
        }
    });
    const QString chosen = FavoritesFileDialog::existingFolder(nullptr, QStringLiteral("Test"), scratch.path());
    QVERIFY(showedFavorite);
    QCOMPARE(chosen, accept ? b : QString());
    // Qt wrote its settings (the folder it last showed)...
    QVERIFY(QSettings(QSettings::UserScope, QStringLiteral("QtProject")).contains(QStringLiteral("FileDialog/lastVisited")));
    // ...but its sidebar is what it was, without the favorites.
    const QVariant after = qtShortcuts();
    if (before.isValid())
    {
        QCOMPARE(after.toStringList(), before.toStringList());
    }
    else
    {
        QVERIFY2(!after.toStringList().join(QLatin1Char(' ')).contains(QStringLiteral("Beta")),
                 qPrintable(after.toStringList().join(QLatin1Char(' '))));
    }
}

void FavoritesFileDialogTests::addButtonUnderTheSidebar()
{
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QPushButton *button = addButton(dialog);
    QListView *view = sidebar(dialog);
    QVERIFY(button);
    QCOMPARE(button->text(), QStringLiteral("Add to Favorites"));
    QVERIFY(button->isVisible());
    QVERIFY(!button->autoDefault()); // Enter chooses the file, not this
    QCOMPARE(button->parentWidget(), view->parentWidget());
    const QRect sidebarRect(view->mapTo(&dialog, QPoint()), view->size());
    const QRect buttonRect(button->mapTo(&dialog, QPoint()), button->size());
    QVERIFY2(buttonRect.top() >= sidebarRect.bottom(), "the button is under the sidebar");
    QVERIFY2(buttonRect.left() < sidebarRect.right() && buttonRect.right() > sidebarRect.left(),
             "in the sidebar's column");
}

void FavoritesFileDialogTests::addsTheShownFolder()
{
    FavoritesFileDialog::setFavorites({b});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), a);
    QPushButton *button = addButton(dialog);
    QVERIFY(button);
    QCOMPARE(dialog.folderToAdd(), a);
    QVERIFY(button->isEnabled());
    QCOMPARE(button->toolTip(), QStringLiteral("Add %1 to the favorites").arg(QDir::toNativeSeparators(a)));
    button->click();
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{b, a})); // at the end
    QCOMPARE(dialog.sidebarUrls().mid(FavoritesFileDialog::kPinnedRows),
             (QList<QUrl>{QUrl::fromLocalFile(b), QUrl::fromLocalFile(a)}));
    QVERIFY(!button->isEnabled());
    QCOMPARE(button->toolTip(), QStringLiteral("Already a favorite"));
    // Somewhere else, it's clickable again.
    enter(dialog, scratch.path());
    QTRY_COMPARE(dialog.directory().absolutePath(), QDir::cleanPath(scratch.path()));
    QTRY_VERIFY(button->isEnabled());
    // Back (Qt's button calls setDirectory): disabled again.
    dialog.findChild<QToolButton *>(QStringLiteral("backButton"))->click();
    QTRY_COMPARE(dialog.directory().absolutePath(), a);
    // (Qt selects the folder typed to leave it, which isn't in the list.)
    QTRY_VERIFY(!button->isEnabled());
}

void FavoritesFileDialogTests::addsTheSelectedFolder()
{
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QPushButton *button = addButton(dialog);
    QVERIFY(button);
    QVERIFY(clickInList(dialog, b));
    QTRY_COMPARE(selected(dialog), QStringList{b});
    QCOMPARE(dialog.folderToAdd(), b);
    QCOMPARE(button->toolTip(), QStringLiteral("Add %1 to the favorites").arg(QDir::toNativeSeparators(b)));
    button->click();
    QCOMPARE(FavoritesFileDialog::favorites(), QStringList{b});
    QVERIFY(!button->isEnabled());
    // Nothing selected: the folder shown.
    dialog.findChild<QListView *>(QStringLiteral("listView"))->clearSelection();
    QCOMPARE(dialog.folderToAdd(), QDir::cleanPath(scratch.path()));
    QVERIFY(button->isEnabled());
}

void FavoritesFileDialogTests::aSelectedFileCountsAsNothing()
{
    const QString file = QDir(a).filePath(QStringLiteral("Imp.json"));
    QFile out(file);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.close();
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), a);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QVERIFY(clickInList(dialog, file));
    QTRY_COMPARE(selected(dialog), QStringList{file});
    QCOMPARE(dialog.folderToAdd(), a);
}

void FavoritesFileDialogTests::homeIsAlwaysThere()
{
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), QDir::homePath());
    QPushButton *button = addButton(dialog);
    QVERIFY(button);
    QVERIFY(!button->isEnabled());
    QCOMPARE(button->toolTip(), QStringLiteral("Home is always in the sidebar"));
}

// As a sidebar click does: another folder, no selection before or after.
void FavoritesFileDialogTests::followsTheFolderWithNothingSelected()
{
    FavoritesFileDialog::setFavorites({a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), a);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QPushButton *button = addButton(dialog);
    QVERIFY(button);
    QVERIFY(!button->isEnabled());
    QCOMPARE(selected(dialog), QStringList());
    dialog.setDirectory(b);
    QTRY_VERIFY(button->isEnabled());
    QCOMPARE(selected(dialog), QStringList());
    QCOMPARE(button->toolTip(), QStringLiteral("Add %1 to the favorites").arg(QDir::toNativeSeparators(b)));
    dialog.setDirectory(a);
    QTRY_VERIFY(!button->isEnabled());
}

void FavoritesFileDialogTests::menuOnlyOnFavorites()
{
    FavoritesFileDialog::setFavorites({a, b});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), a);
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    QPushButton *button = addButton(dialog);
    QVERIFY(!button->isEnabled()); // a is a favorite
    QVERIFY(!dialog.sidebarMenu(rowRect(view, 0).center())); // Computer
    QVERIFY(!dialog.sidebarMenu(rowRect(view, 1).center())); // Home
    QVERIFY(!dialog.sidebarMenu(QPoint(5, view->viewport()->height() - 2))); // no row
    std::unique_ptr<QMenu> menu(dialog.sidebarMenu(rowRect(view, 2).center()));
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 1);
    QCOMPARE(menu->actions().first()->text(), QStringLiteral("Remove from Favorites"));
    menu->actions().first()->trigger();
    QCOMPARE(FavoritesFileDialog::favorites(), QStringList{b});
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({b}));
    QVERIFY(button->isEnabled()); // a can be added again
}

// Qt's own menu (Remove on every row) is gone: a right-click on Computer
// shows nothing, one on a favorite shows ours.
void FavoritesFileDialogTests::rightClickShowsOurMenu()
{
    FavoritesFileDialog::setFavorites({a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    emit view->customContextMenuRequested(rowRect(view, 0).center());
    QTest::qWait(50);
    QVERIFY(!QApplication::activePopupWidget());
    emit view->customContextMenuRequested(rowRect(view, 2).center());
    QTRY_VERIFY(QApplication::activePopupWidget());
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 1);
    QCOMPARE(menu->actions().first()->text(), QStringLiteral("Remove from Favorites"));
    menu->close();
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({a}));
}

void FavoritesFileDialogTests::dragToReorder()
{
    FavoritesFileDialog::setFavorites({a, b});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    // b onto the top edge of a: before it.
    QVERIFY(dragOverTaken(view, {QUrl::fromLocalFile(b)}, rowRect(view, 2).topLeft() + QPoint(10, 1)));
    QVERIFY(drop(view, {QUrl::fromLocalFile(b)}, rowRect(view, 2).topLeft() + QPoint(10, 1)));
    QTRY_COMPARE(FavoritesFileDialog::favorites(), (QStringList{b, a}));
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({b, a}));
}

void FavoritesFileDialogTests::nothingDropsOnOrAboveThePinned()
{
    FavoritesFileDialog::setFavorites({a, b});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    const QList<QPoint> spots{rowRect(view, 0).topLeft() + QPoint(10, 1), rowRect(view, 0).center(),
                              rowRect(view, 1).center(), rowRect(view, 1).bottomLeft() + QPoint(10, -1)};
    for (const QPoint &spot : spots)
    {
        // The drag shows it can't go there, and the drop is refused.
        QVERIFY2(!dragOverTaken(view, {QUrl::fromLocalFile(b)}, spot),
                 qPrintable(QStringLiteral("%1,%2").arg(spot.x()).arg(spot.y())));
        QVERIFY2(!drop(view, {QUrl::fromLocalFile(b)}, spot), qPrintable(QStringLiteral("%1,%2").arg(spot.x()).arg(spot.y())));
    }
    QTest::qWait(20);
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{a, b}));
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({a, b}));
}

void FavoritesFileDialogTests::dropAFolderFromTheList()
{
    const QString c = scratch.filePath(QStringLiteral("Gamma"));
    QVERIFY(QDir().mkpath(c));
    FavoritesFileDialog::setFavorites({a, b});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    QVERIFY(drop(view, {QUrl::fromLocalFile(c)}, QPoint(10, view->viewport()->height() - 3))); // below the rows
    QTRY_COMPARE(FavoritesFileDialog::favorites(), (QStringList{a, b, c}));
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({a, b, c}));
    QVERIFY(QDir(c).removeRecursively());
}

void FavoritesFileDialogTests::homeDroppedStaysPinned()
{
    FavoritesFileDialog::setFavorites({a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    drop(view, {QUrl::fromLocalFile(QDir::homePath())}, QPoint(10, view->viewport()->height() - 3));
    QTest::qWait(20);
    QTRY_COMPARE(dialog.sidebarUrls(), pinnedAnd({a}));
    QCOMPARE(FavoritesFileDialog::favorites(), QStringList{a});
}

// However the sidebar changes, Computer and Home end up first again and
// the favorites are what follows.
void FavoritesFileDialogTests::pinnedComeBack()
{
    FavoritesFileDialog::setFavorites({a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.setSidebarUrls({QUrl::fromLocalFile(b), QUrl(QStringLiteral("file:")), QUrl::fromLocalFile(a),
                           QUrl::fromLocalFile(QDir::homePath())});
    QTRY_COMPARE(dialog.sidebarUrls(), pinnedAnd({b, a}));
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{b, a}));
    // Home in its place, Computer not.
    dialog.setSidebarUrls({QUrl::fromLocalFile(a), QUrl::fromLocalFile(QDir::homePath()),
                           QUrl(QStringLiteral("file:")), QUrl::fromLocalFile(b)});
    QTRY_COMPARE(dialog.sidebarUrls(), pinnedAnd({a, b}));
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{a, b}));
}

void FavoritesFileDialogTests::missingIsGreyedAndKept()
{
    const QString missing = scratch.filePath(QStringLiteral("Unmounted"));
    FavoritesFileDialog::setFavorites({a, missing});
    {
        FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QTest::qWait(100); // Qt's sidebar updates its rows as the folders load
        QListView *view = sidebar(dialog);
        QCOMPARE(dialog.sidebarUrls(), pinnedAnd({a, missing}));
        const QModelIndex gone = view->model()->index(3, 0);
        QVERIFY(!(view->model()->flags(gone) & Qt::ItemIsEnabled));
        QCOMPARE(gone.data(Qt::UserRole + 2).toBool(), false);
        QCOMPARE(gone.data(Qt::ToolTipRole).toString(),
                 QStringLiteral("%1 (not found)").arg(QDir::toNativeSeparators(missing)));
        const QModelIndex there = view->model()->index(2, 0);
        QVERIFY(view->model()->flags(there) & Qt::ItemIsEnabled);
        QCOMPARE(there.data(Qt::ToolTipRole).toString(), a);
        for (int row : {0, 1})
        {
            QVERIFY(view->model()->flags(view->model()->index(row, 0)) & Qt::ItemIsEnabled);
        }
    }
    QCOMPARE(FavoritesFileDialog::favorites(), (QStringList{a, missing})); // kept
}

void FavoritesFileDialogTests::missingCantBeClicked()
{
    const QString missing = scratch.filePath(QStringLiteral("Unmounted"));
    FavoritesFileDialog::setFavorites({missing, a});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, rowRect(view, 2).center());
    QTest::qWait(100);
    QCOMPARE(dialog.directory().absolutePath(), QDir::cleanPath(scratch.path()));
    // An existing favorite still takes you there.
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, rowRect(view, 3).center());
    QTRY_COMPARE(dialog.directory().absolutePath(), a);
}

void FavoritesFileDialogTests::missingCanBeRemoved()
{
    const QString missing = scratch.filePath(QStringLiteral("Unmounted"));
    FavoritesFileDialog::setFavorites({a, missing});
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    dialog.resize(800, 500);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QListView *view = sidebar(dialog);
    std::unique_ptr<QMenu> menu(dialog.sidebarMenu(rowRect(view, 3).center()));
    QVERIFY(menu);
    menu->actions().first()->trigger();
    QCOMPARE(FavoritesFileDialog::favorites(), QStringList{a});
    QCOMPARE(dialog.sidebarUrls(), pinnedAnd({a}));
}

void FavoritesFileDialogTests::missingComesBack()
{
    const QString later = scratch.filePath(QStringLiteral("Mounted Later"));
    FavoritesFileDialog::setFavorites({later});
    {
        FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
        QListView *view = sidebar(dialog);
        QVERIFY(!(view->model()->flags(view->model()->index(2, 0)) & Qt::ItemIsEnabled));
    }
    QVERIFY(QDir().mkpath(later));
    FavoritesFileDialog dialog(nullptr, QStringLiteral("Test"), scratch.path());
    QListView *view = sidebar(dialog);
    const QModelIndex back = view->model()->index(2, 0);
    QVERIFY(view->model()->flags(back) & Qt::ItemIsEnabled);
    QVERIFY(back.data(Qt::UserRole + 2).toBool());
    QCOMPARE(back.data(Qt::ToolTipRole).toString(), later);
    QVERIFY(QDir(later).removeRecursively());
}

QTEST_MAIN(FavoritesFileDialogTests)
#include "FavoritesFileDialogTests.moc"
