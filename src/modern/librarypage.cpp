/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "ui_mainwindow.h"

#include <QHeaderView>
#include <QShortcut>
#include <QTimer>

void modern::buildLibraryPage(Ui::MainWindow &u)
{
    auto *box = pageLayout(u.tabLibrary);
    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    box->addLayout(bar);
    box->addSpacing(4);

    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(heading(QObject::tr("Library"), u.tabLibrary));
    auto *countLabel = caption(QString(), u.tabLibrary);
    countLabel->setWordWrap(false);
    countLabel->hide();
    titles->addWidget(countLabel);

    bar->addLayout(titles, 1);
    bar->addWidget(u.pbLibraryCancel);
    // Cancel is never disabled, but it only does something while the rest of the page is
    auto syncCancel = [&u]() { u.pbLibraryCancel->setVisible(!u.pbLibraryRefresh->isEnabled()); };
    new Watch(u.pbLibraryRefresh, {QEvent::EnabledChange}, syncCancel);
    syncCancel();
    setRole(u.pbLibraryHome, Role::Secondary, "house");
    setRole(u.pbLibraryUp, Role::Secondary, "arrow-up");
    setRole(u.pbLibraryRefresh, Role::Secondary, "refresh-cw");
    setRole(u.pbLibraryDowloadFolder, Role::Secondary, "folder-open");
    setRole(u.pbLibraryCancel, Role::Danger, "x");
    bar->addWidget(u.pbLibraryHome);
    bar->addWidget(u.pbLibraryUp);
    bar->addWidget(u.pbLibraryRefresh);
    bar->addWidget(u.pbLibraryDowloadFolder);
    u.pbLibraryQuit->hide();

    auto *table = u.tableWidgetLibrary;
    styleTable(table, 52);
    installPlainRows(table, true);
    table->horizontalHeader()->setTextElideMode(Qt::ElideLeft);
    if (auto *path = table->horizontalHeaderItem(1))
        path->setTextAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    auto *search = tableFilter(table, 1, u.tabLibrary);
    box->addWidget(search);

    auto syncCount = [table, search, countLabel]() {
        const int total = table->rowCount();
        if (total == 0) {
            countLabel->hide();
            return;
        }
        const bool filtering = !search->text().trimmed().isEmpty();
        if (!filtering) {
            countLabel->setText(QObject::tr("%1 items").arg(total));
        } else {
            int shown = 0;
            for (int i = 0; i < total; ++i) {
                if (!table->isRowHidden(i))
                    ++shown;
            }
            countLabel->setText(QObject::tr("%1 of %2 matching").arg(shown).arg(total));
        }
        countLabel->show();
    };

    auto *countTimer = new QTimer(u.tabLibrary);
    countTimer->setSingleShot(true);
    countTimer->setInterval(80);
    QObject::connect(countTimer, &QTimer::timeout, u.tabLibrary, syncCount);
    auto scheduleCount = [countTimer]() {
        if (!countTimer->isActive())
            countTimer->start();
    };
    QObject::connect(search, &QLineEdit::textChanged, u.tabLibrary, syncCount);
    QObject::connect(table->model(), &QAbstractItemModel::rowsInserted, u.tabLibrary, scheduleCount);
    QObject::connect(table->model(), &QAbstractItemModel::rowsRemoved, u.tabLibrary, scheduleCount);
    QObject::connect(table->model(), &QAbstractItemModel::modelReset, u.tabLibrary, scheduleCount);
    new Watch(countLabel, {QEvent::LanguageChange}, syncCount);

    // Ctrl+F only while the library is on screen
    auto *find = new QShortcut(QKeySequence::Find, u.tabLibrary);
    find->setContext(Qt::WindowShortcut);
    QObject::connect(find, &QShortcut::activated, search, [search, &u]() {
        if (!u.tabLibrary->isVisible() || hasActiveOverlay(u.tabLibrary->window()))
            return;
        search->setFocus(Qt::ShortcutFocusReason);
        search->selectAll();
    });
    // Another folder: start over with every row
    auto clearIfEmpty = [table, search]() {
        if (table->rowCount() == 0)
            search->clear();
    };
    QObject::connect(table->model(), &QAbstractItemModel::rowsRemoved, search, clearIfEmpty);
    QObject::connect(table->model(), &QAbstractItemModel::modelReset, search, clearIfEmpty);
    box->addWidget(table, 1);
    emptyState(table, "library", QObject::tr("This folder is empty"),
               QObject::tr("Files saved here will appear in your library."));

    auto *card = overlay(u.tabLibrary, u.labelLibraryWidgetOverMainTable);
    closeOnEscape(card, u.pbLibraryCancelRename);
    auto *dialog = new QVBoxLayout(card);
    dialog->setContentsMargins(24, 22, 24, 22);
    dialog->setSpacing(14);
    u.labelLibrarySetNewFileName->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelLibrarySetNewFileName->setProperty("modern", "section");
    u.plainTextLibrarySetNewName->setMaximumHeight(96);
    setRole(u.pbLibrarySetNewFileName, Role::Primary);
    setRole(u.pbLibraryCancelRename, Role::Secondary);
    u.labelLibrarySetNewFileName->setWordWrap(true);
    dialog->addWidget(u.labelLibrarySetNewFileName);
    dialog->addWidget(u.plainTextLibrarySetNewName);
    auto *actions = new QHBoxLayout;
    dialog->addLayout(actions);
    actions->addStretch();
    actions->addWidget(u.pbLibraryCancelRename);
    actions->addWidget(u.pbLibrarySetNewFileName);
}
