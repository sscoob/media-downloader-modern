/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "constants.h"
#include "motion.h"
#include "textparse.h"
#include "theme.h"
#include "widgets.h"
#include "ui_mainwindow.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHeaderView>
#include <QMenu>
#include <QPainter>
#include <QPair>
#include <QPointer>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTransform>

namespace
{
class LibraryDelegate : public QStyledItemDelegate
{
public:
    explicit LibraryDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        if (index.column() != 1)
            return;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const auto &t = modern::tokens();
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;

        if (selected || hovered) {
            const QRectF bgRect = QRectF(option.rect).adjusted(2, 2, -2, -2);
            painter->setPen(selected ? QPen(modern::blend(t.border, t.accent, 0.45), 1.0) : Qt::NoPen);
            painter->setBrush(selected ? modern::blend(t.surface, t.accent, 0.12) : t.hover);
            painter->drawRoundedRect(bgRect, 10, 10);
        }

        const QString name = index.data(Qt::DisplayRole).toString();
        const qint64 sizeBytes = index.data(modern::SizeRole).toLongLong();
        const qint64 modifiedSecs = index.data(modern::DateRole).toLongLong();
        const bool isFolder = index.data(modern::IsFolderRole).toBool();
        const int mediaKind = index.data(modern::MediaKindRole).toInt();

        QString iconName = QStringLiteral("file");
        QColor iconColor = t.muted;
        if (mediaKind == 3) {
            iconName = QStringLiteral("folder");
            iconColor = t.accent;
        } else if (mediaKind == 1) {
            iconName = QStringLiteral("film");
            iconColor = t.text;
        } else if (mediaKind == 2) {
            iconName = QStringLiteral("music");
            iconColor = t.text;
        }

        const int tileSize = 34;
        const int iconSize = 17;
        const QPixmap pm = modern::pixmap(iconName, iconColor, iconSize);

        QString extTag;
        if (!isFolder && option.rect.width() >= 440) {
            const QString suffix = QFileInfo(name).suffix().toUpper();
            if (!suffix.isEmpty() && suffix.size() <= 5)
                extTag = suffix;
        }

        QString meta = isFolder ? QObject::tr("Folder") : modern::formatByteSize(sizeBytes);
        if (option.rect.width() >= 520 && modifiedSecs > 0)
            meta += QStringLiteral(" · ") + modern::formatShortDate(modifiedSecs);

        QFont font = option.font;
        if (option.widget)
            font = font.resolve(option.widget->font());

        QFont metaFont = font;
        if (metaFont.pointSizeF() > 0)
            metaFont.setPointSizeF(qMax(8.0, metaFont.pointSizeF() - 1.0));

        QFont tagFont = font;
        if (tagFont.pointSizeF() > 0)
            tagFont.setPointSizeF(qMax(7.5, tagFont.pointSizeF() - 2.0));
        tagFont.setWeight(QFont::DemiBold);

        const QFontMetrics fm(font, painter->device());
        const QFontMetrics metaFm(metaFont, painter->device());
        const QFontMetrics tagFm(tagFont, painter->device());
        const int metaW = meta.isEmpty() ? 0 : metaFm.horizontalAdvance(meta);
        const int tagW = extTag.isEmpty() ? 0 : (tagFm.horizontalAdvance(extTag) + 12);
        const int tagGap = (tagW > 0 && metaW > 0) ? 8 : 0;
        const int rightSpan = metaW + tagW + tagGap;

        const bool rtl = (option.direction == Qt::RightToLeft);
        const QRect content = option.rect.adjusted(10, 0, -12, 0);
        const int tileY = content.top() + (content.height() - tileSize) / 2;

        QRect tileRect;
        QRect textRect;
        QRect metaRect;
        QRect tagRect;

        if (!rtl) {
            tileRect = QRect(content.left(), tileY, tileSize, tileSize);
            const int textLeft = tileRect.right() + 1 + 12;
            const int metaRight = content.right();
            const int textRight = rightSpan > 0 ? (metaRight - rightSpan - 12) : metaRight;
            textRect = QRect(textLeft, content.top(), qMax(0, textRight - textLeft + 1), content.height());
            metaRect = QRect(metaRight - metaW + 1, content.top(), metaW, content.height());
            const int tagH = tagFm.height() + 5;
            const int tagY = content.top() + (content.height() - tagH) / 2;
            tagRect = QRect(metaRect.left() - tagGap - tagW, tagY, tagW, tagH);
        } else {
            tileRect = QRect(content.right() - tileSize + 1, tileY, tileSize, tileSize);
            const int textRight = tileRect.left() - 1 - 12;
            const int metaLeft = content.left();
            const int textLeft = rightSpan > 0 ? (metaLeft + rightSpan + 12) : metaLeft;
            textRect = QRect(textLeft, content.top(), qMax(0, textRight - textLeft + 1), content.height());
            metaRect = QRect(metaLeft, content.top(), metaW, content.height());
            const int tagH = tagFm.height() + 5;
            const int tagY = content.top() + (content.height() - tagH) / 2;
            tagRect = QRect(metaRect.right() + 1 + tagGap, tagY, tagW, tagH);
        }

        // Crisp rounded icon tile backdrop
        const QColor tileFill = (mediaKind == 3)
            ? modern::blend(t.field, t.accent, t.dark ? 0.14 : 0.10)
            : t.field;
        const QColor tileBorder = (mediaKind == 3)
            ? modern::blend(t.border, t.accent, 0.35)
            : t.border;
        painter->setPen(QPen(tileBorder, 1.0));
        painter->setBrush(tileFill);
        painter->drawRoundedRect(QRectF(tileRect).adjusted(0.5, 0.5, -0.5, -0.5), 9.0, 9.0);

        const QRect iconRect(tileRect.left() + (tileSize - iconSize) / 2,
                             tileRect.top() + (tileSize - iconSize) / 2,
                             iconSize, iconSize);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter->drawPixmap(iconRect, pm);

        if (textRect.width() > 0) {
            painter->setPen(t.text);
            painter->setFont(font);
            const QString elided = fm.elidedText(name, Qt::ElideMiddle, textRect.width());
            painter->drawText(textRect,
                              (rtl ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextSingleLine,
                              elided);
        }

        if (tagW > 0 && tagRect.width() > 0) {
            painter->setPen(QPen(t.border, 1.0));
            painter->setBrush(t.field);
            painter->drawRoundedRect(QRectF(tagRect).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
            painter->setPen(t.muted);
            painter->setFont(tagFont);
            painter->drawText(tagRect, Qt::AlignCenter | Qt::TextSingleLine, extTag);
        }

        if (metaW > 0 && metaRect.width() > 0) {
            painter->setPen(t.muted);
            painter->setFont(metaFont);
            painter->drawText(metaRect,
                              (rtl ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter | Qt::TextSingleLine,
                              meta);
        }

        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(qMax(s.height() + 14, 52));
        return s;
    }
};

bool pathsEqual(const QString &a, const QString &b)
{
    const QString ca = QDir::cleanPath(a);
    const QString cb = QDir::cleanPath(b);
#ifdef Q_OS_WIN
    return ca.compare(cb, Qt::CaseInsensitive) == 0;
#else
    return ca == cb;
#endif
}

QList<QPair<QString, QString>> buildBreadcrumbs(const QString &rootRaw, const QString &curRaw)
{
    QList<QPair<QString, QString>> out;
    const QString cur = QDir::cleanPath(curRaw);
    if (cur.isEmpty())
        return out;

    const QString root = rootRaw.isEmpty() ? cur : QDir::cleanPath(rootRaw);
    QString rootLabel = QFileInfo(root).fileName();
    if (rootLabel.isEmpty())
        rootLabel = QDir::toNativeSeparators(root);

    if (pathsEqual(root, cur)) {
        out.append(qMakePair(rootLabel, root));
        return out;
    }

    const QString prefix = root.endsWith(QLatin1Char('/')) ? root : (root + QLatin1Char('/'));
#ifdef Q_OS_WIN
    const bool insideRoot = cur.startsWith(prefix, Qt::CaseInsensitive);
#else
    const bool insideRoot = cur.startsWith(prefix);
#endif

    if (insideRoot) {
        out.append(qMakePair(rootLabel, root));
        const QString rel = cur.mid(prefix.size());
        const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString acc = root;
        for (const QString &part : parts) {
            acc = QDir(acc).filePath(part);
            out.append(qMakePair(part, acc));
        }
    } else {
        out.append(qMakePair(QDir::toNativeSeparators(cur), cur));
    }

    return out;
}
} // namespace

void modern::buildLibraryPage(Ui::MainWindow &ui)
{
    buildLibraryPage(ui, ShellActions{});
}

void modern::buildLibraryPage(Ui::MainWindow &ui, const ShellActions &actions)
{
    auto *box = pageLayout(ui.tabLibrary);
    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    box->addLayout(bar);
    box->addSpacing(4);

    auto *titles = new QVBoxLayout;
    titles->setSpacing(2);
    titles->addWidget(heading(QObject::tr("Library"), ui.tabLibrary));
    auto *countLabel = caption(QString(), ui.tabLibrary);
    countLabel->setWordWrap(false);
    countLabel->hide();
    titles->addWidget(countLabel);

    bar->addLayout(titles, 1);
    bar->addWidget(ui.pbLibraryCancel);

    QPointer<QPushButton> cancelPtr(ui.pbLibraryCancel);
    QPointer<QPushButton> refreshPtr(ui.pbLibraryRefresh);
    auto syncCancel = [cancelPtr, refreshPtr]() {
        if (cancelPtr && refreshPtr)
            cancelPtr->setVisible(!refreshPtr->isEnabled());
    };
    new Watch(ui.pbLibraryRefresh, {QEvent::EnabledChange}, syncCancel);
    syncCancel();

    setRole(ui.pbLibraryHome, Role::Secondary, "house");
    setRole(ui.pbLibraryUp, Role::Secondary, "arrow-up");
    setRole(ui.pbLibraryRefresh, Role::Secondary, "refresh-cw");
    setRole(ui.pbLibraryDowloadFolder, Role::Secondary, "folder-open");
    setRole(ui.pbLibraryCancel, Role::Danger, "x");
    bar->addWidget(ui.pbLibraryHome);
    bar->addWidget(ui.pbLibraryUp);
    bar->addWidget(ui.pbLibraryRefresh);
    bar->addWidget(ui.pbLibraryDowloadFolder);
    ui.pbLibraryQuit->hide();

    auto *table = ui.tableWidgetLibrary;
    styleTable(table, 52);
    table->setProperty(prop::modern, "cards");
    table->setItemDelegate(new LibraryDelegate(table));
    table->setColumnHidden(0, true);
    table->horizontalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setWordWrap(false);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table->setMouseTracking(true);

    QPointer<QTableWidget> tablePtr(table);
    onThemeChanged(table, [tablePtr]() {
        if (tablePtr)
            tablePtr->viewport()->update();
    });
    QObject::connect(table, &QTableWidget::itemSelectionChanged, table, [tablePtr]() {
        if (tablePtr)
            tablePtr->viewport()->update();
    });

    // Clickable breadcrumb bar
    auto *crumbBar = new QHBoxLayout;
    crumbBar->setContentsMargins(0, 0, 0, 0);
    crumbBar->setSpacing(4);
    auto *crumbItems = new QHBoxLayout;
    crumbItems->setContentsMargins(0, 0, 0, 0);
    crumbItems->setSpacing(2);
    crumbBar->addLayout(crumbItems);
    crumbBar->addStretch(1);

    auto *copyPathBtn = new QPushButton(ui.tabLibrary);
    copyPathBtn->setToolTip(QObject::tr("Copy folder path"));
    setRole(copyPathBtn, Role::Icon, "copy");
    crumbBar->addWidget(copyPathBtn);
    box->addLayout(crumbBar);

    const auto getCurrentPath = actions.libraryCurrentPath;
    const auto getRootPath = actions.libraryRootPath;
    const auto navigateTo = actions.libraryNavigateTo;

    auto currentPath = [getCurrentPath, tablePtr]() -> QString {
        if (getCurrentPath) {
            const QString p = getCurrentPath();
            if (!p.isEmpty())
                return QDir::cleanPath(p);
        }
        if (tablePtr) {
            if (auto *hdr = tablePtr->horizontalHeaderItem(1))
                return QDir::cleanPath(hdr->text());
        }
        return QString();
    };

    QObject::connect(copyPathBtn, &QPushButton::clicked, ui.tabLibrary, [currentPath]() {
        const QString cur = currentPath();
        if (cur.isEmpty())
            return;
        if (auto *cb = QApplication::clipboard()) {
            cb->setText(QDir::toNativeSeparators(cur));
            modern::toast(QObject::tr("Path copied"));
        }
    });

    QPointer<QWidget> tabPtr(ui.tabLibrary);
    auto rebuildCrumbs = [tabPtr, crumbItems, currentPath, getRootPath, navigateTo,
                          previous = QString(), previousRoot = QString(), wasRtl = false]() mutable {
        if (!tabPtr)
            return;
        const QString cur = currentPath();
        const QString root = getRootPath ? getRootPath() : cur;
        const bool rtl = tabPtr->isRightToLeft();
        if (crumbItems->count() && cur == previous && root == previousRoot && rtl == wasRtl)
            return;
        previous = cur;
        previousRoot = root;
        wasRtl = rtl;
        while (QLayoutItem *child = crumbItems->takeAt(0)) {
            if (QWidget *w = child->widget())
                w->deleteLater();
            delete child;
        }
        const auto segments = buildBreadcrumbs(root, cur);

        for (int i = 0; i < segments.size(); ++i) {
            if (i > 0) {
                auto *sep = new QLabel(tabPtr);
                auto updateSep = [sep, rtl]() {
                    QPixmap pm = modern::pixmap(QStringLiteral("chevron-right"), modern::tokens().muted, 14);
                    if (rtl)
                        pm = pm.transformed(QTransform().scale(-1, 1));
                    sep->setPixmap(pm);
                };
                updateSep();
                modern::onThemeChanged(sep, updateSep);
                crumbItems->addWidget(sep);
            }
            QString label = segments[i].first;
        label.replace(QLatin1Char('&'), QStringLiteral("&&"));
            const QString targetPath = segments[i].second;
            auto *btn = new QPushButton(label, tabPtr);
        btn->setToolTip(QDir::toNativeSeparators(targetPath));
            modern::setRole(btn, modern::Role::Ghost);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
            if (i == segments.size() - 1) {
                QFont f = btn->font();
                f.setBold(true);
                btn->setFont(f);
            }
            QObject::connect(btn, &QPushButton::clicked, tabPtr, [navigateTo, targetPath]() {
                if (navigateTo)
                    navigateTo(targetPath);
            });
            crumbItems->addWidget(btn);
        }
    };
    rebuildCrumbs();

    // Search, media-type filter chips, and Sort menu
    // Keep search's parentWidget() == ui.tabLibrary so snapshot/Ctrl+F checks pass.
    auto *controlsBar = new QHBoxLayout;
    controlsBar->setContentsMargins(0, 0, 0, 0);
    controlsBar->setSpacing(6);

    auto *search = new QLineEdit(ui.tabLibrary);
    search->setProperty("modernSearch", true);
    search->setPlaceholderText(QObject::tr("Search the library"));
    search->setAccessibleName(QObject::tr("Search the library"));
    search->setClearButtonEnabled(true);
    auto *searchAction = search->addAction(icon(QStringLiteral("search"), tokens().muted), QLineEdit::LeadingPosition);
    onThemeChanged(search, [searchAction]() {
        searchAction->setIcon(icon(QStringLiteral("search"), tokens().muted));
    });
    auto *clearSearch = new QShortcut(QKeySequence(Qt::Key_Escape), search);
    clearSearch->setContext(Qt::WidgetShortcut);
    controlsBar->addWidget(search, 1);

    auto *chipGroup = new QButtonGroup(ui.tabLibrary);
    chipGroup->setExclusive(true);
    auto makeChip = [&](const QString &label, int kind) -> QPushButton * {
        auto *chip = new QPushButton(label, ui.tabLibrary);
        chip->setProperty(prop::modern, QStringLiteral("chip"));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        chipGroup->addButton(chip, kind);
        controlsBar->addWidget(chip);
        return chip;
    };

    auto *allChip = makeChip(QObject::tr("All"), -2);
    QObject::connect(clearSearch, &QShortcut::activated, search, [search, allChip]() {
        search->clear();
        allChip->setChecked(true);
    });
    makeChip(QObject::tr("Video"), 1);
    makeChip(QObject::tr("Audio"), 2);
    makeChip(QObject::tr("Folders"), 3);
    allChip->setChecked(true);

    auto *sortBtn = new QPushButton(QObject::tr("Sort"), ui.tabLibrary);
    sortBtn->setProperty("hasMenu", true);
    setRole(sortBtn, Role::Ghost, QStringLiteral("arrow-up-down"));
    sortBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto *sortMenu = new QMenu(sortBtn);

    struct SortChoice
    {
        QAction *action;
        int mode;
        bool asc;
    };
    QList<SortChoice> sortChoices;
    auto *sortActionGroup = new QActionGroup(sortMenu);
    sortActionGroup->setExclusive(true);
    auto addSortChoice = [&](const QString &title, int mode, bool asc) {
        QAction *ac = sortMenu->addAction(title);
        ac->setCheckable(true);
        sortActionGroup->addAction(ac);
        sortChoices.append({ac, mode, asc});
    };

    addSortChoice(QObject::tr("Newest first"), 0, false);
    addSortChoice(QObject::tr("Oldest first"), 0, true);
    addSortChoice(QObject::tr("Name A-Z"), 1, true);
    addSortChoice(QObject::tr("Name Z-A"), 1, false);
    addSortChoice(QObject::tr("Largest first"), 2, false);
    addSortChoice(QObject::tr("Smallest first"), 2, true);
    sortMenu->addSeparator();
    QAction *foldersFirstAc = sortMenu->addAction(QObject::tr("Folders first"));
    foldersFirstAc->setCheckable(true);

    const auto getSort = actions.libraryGetSort;
    const auto setSort = actions.librarySetSort;

    QObject::connect(sortMenu, &QMenu::aboutToShow, sortMenu, [getSort, sortChoices, foldersFirstAc]() {
        int mode = 1;
        bool asc = true;
        bool foldersFirst = true;
        if (getSort)
            getSort(mode, asc, foldersFirst);
        for (const auto &c : sortChoices) {
            if (c.mode == mode && c.asc == asc) {
                c.action->setChecked(true);
                break;
            }
        }
        foldersFirstAc->setChecked(foldersFirst);
    });

    for (const auto &c : sortChoices) {
        const int itemMode = c.mode;
        const bool itemAsc = c.asc;
        QObject::connect(c.action, &QAction::triggered, sortMenu, [getSort, setSort, itemMode, itemAsc]() {
            int mode = itemMode;
            bool asc = itemAsc;
            bool foldersFirst = true;
            if (getSort)
                getSort(mode, asc, foldersFirst);
            if (setSort)
                setSort(itemMode, itemAsc, foldersFirst);
        });
    }

    QObject::connect(foldersFirstAc, &QAction::triggered, sortMenu, [getSort, setSort](bool checked) {
        int mode = 1;
        bool asc = true;
        bool foldersFirst = checked;
        if (getSort)
            getSort(mode, asc, foldersFirst);
        if (setSort)
            setSort(mode, asc, checked);
    });

    sortBtn->setMenu(sortMenu);
    controlsBar->addWidget(sortBtn);
    box->addLayout(controlsBar);

    QPointer<QLineEdit> searchPtr(search);
    QPointer<QLabel> countPtr(countLabel);
    QPointer<QButtonGroup> groupPtr(chipGroup);
    const auto getTotalBytes = actions.libraryTotalBytes;

    auto syncCount = [tablePtr, searchPtr, countPtr, groupPtr, getTotalBytes]() {
        if (!tablePtr || !searchPtr || !countPtr || !groupPtr)
            return;
        const int total = tablePtr->rowCount();
        if (total == 0) {
            countPtr->hide();
            return;
        }
        const int activeKind = groupPtr->checkedId();
        const bool filtering = !searchPtr->text().trimmed().isEmpty() || activeKind >= 0;

        if (!filtering) {
            qint64 totalBytes = getTotalBytes ? getTotalBytes() : 0;
            if (totalBytes <= 0) {
                for (int i = 0; i < total; ++i) {
                    if (auto *item = tablePtr->item(i, 1)) {
                        if (!item->data(modern::IsFolderRole).toBool())
                            totalBytes += item->data(modern::SizeRole).toLongLong();
                    }
                }
            }
            QString text = QObject::tr("%1 items").arg(total);
            if (totalBytes > 0)
                text += QStringLiteral(" · ") + modern::formatByteSize(totalBytes);
            countPtr->setText(text);
        } else {
            int shown = 0;
            qint64 visibleBytes = 0;
            for (int i = 0; i < total; ++i) {
                if (!tablePtr->isRowHidden(i)) {
                    ++shown;
                    if (auto *item = tablePtr->item(i, 1)) {
                        if (!item->data(modern::IsFolderRole).toBool())
                            visibleBytes += item->data(modern::SizeRole).toLongLong();
                    }
                }
            }
            QString text = QObject::tr("%1 of %2 matching").arg(shown).arg(total);
            if (visibleBytes > 0)
                text += QStringLiteral(" · ") + modern::formatByteSize(visibleBytes);
            countPtr->setText(text);
        }
        countPtr->show();
    };

    auto scheduleCount = later(ui.tabLibrary, 80, syncCount);
    auto applyFilter = [tablePtr, searchPtr, groupPtr, scheduleCount](int first, int last) {
        if (!tablePtr || !searchPtr || !groupPtr)
            return;
        const QString query = searchPtr->text().trimmed();
        const int targetKind = groupPtr->checkedId();

        for (int i = first; i <= last && i < tablePtr->rowCount(); ++i) {
            auto *item = tablePtr->item(i, 1);
            const bool textMatch = query.isEmpty() || (item && item->text().contains(query, Qt::CaseInsensitive));
            const int rowKind = item ? item->data(modern::MediaKindRole).toInt() : 0;
            const bool kindMatch = (targetKind < 0) || (rowKind == targetKind);
            const bool hidden = !(textMatch && kindMatch);

            if (tablePtr->isRowHidden(i) == hidden)
                continue;
            tablePtr->setRowHidden(i, hidden);

            if (hidden) {
                for (int c = 0; c < tablePtr->columnCount(); ++c) {
                    if (auto *cell = tablePtr->item(i, c))
                        cell->setSelected(false);
                }
            }
        }
        refreshEmptyState(tablePtr);
        scheduleCount();
    };

    QObject::connect(search, &QLineEdit::textChanged, table, [tablePtr, applyFilter]() {
        if (tablePtr)
            applyFilter(0, tablePtr->rowCount() - 1);
    });

    for (QAbstractButton *btn : chipGroup->buttons()) {
        QObject::connect(btn, &QAbstractButton::toggled, table, [tablePtr, applyFilter](bool checked) {
            if (checked && tablePtr)
                applyFilter(0, tablePtr->rowCount() - 1);
        });
    }

    QObject::connect(table->model(), &QAbstractItemModel::dataChanged, search,
                     [applyFilter](const QModelIndex &a, const QModelIndex &b) {
                         applyFilter(a.row(), b.row());
                     });
    QObject::connect(table->model(), &QAbstractItemModel::rowsInserted, search,
                     [applyFilter](const QModelIndex &, int a, int b) {
                         applyFilter(a, b);
                     });

    auto scheduleCrumbs = later(ui.tabLibrary, 40, rebuildCrumbs);
    new Watch(ui.tabLibrary, {QEvent::LayoutDirectionChange, QEvent::Show}, scheduleCrumbs);
    QObject::connect(table->model(), &QAbstractItemModel::rowsRemoved, search, scheduleCount);
    QObject::connect(table->model(), &QAbstractItemModel::modelReset, search, scheduleCount);
    QObject::connect(table->model(), &QAbstractItemModel::rowsInserted, search, scheduleCrumbs);
    QObject::connect(table->model(), &QAbstractItemModel::modelReset, search, scheduleCrumbs);
    QObject::connect(table->model(), &QAbstractItemModel::headerDataChanged, ui.tabLibrary,
                     [scheduleCrumbs](Qt::Orientation, int, int) {
                         scheduleCrumbs();
                     });
    new Watch(countLabel, {QEvent::LanguageChange}, syncCount);

    // Another folder: start over with every row
    QPointer<QPushButton> allChipPtr(allChip);
    auto clearIfEmpty = [tablePtr, searchPtr, allChipPtr]() {
        if (tablePtr && tablePtr->rowCount() == 0) {
            if (searchPtr)
                searchPtr->clear();
            if (allChipPtr)
                allChipPtr->setChecked(true);
            refreshEmptyState(tablePtr);
        }
    };
    QObject::connect(table->model(), &QAbstractItemModel::rowsRemoved, search, clearIfEmpty);
    QObject::connect(table->model(), &QAbstractItemModel::modelReset, search, clearIfEmpty);

    box->addWidget(table, 1);
    emptyState(table, "library", QObject::tr("This folder is empty"),
               QObject::tr("Files saved here will appear in your library."));

    auto *card = overlay(ui.tabLibrary, ui.labelLibraryWidgetOverMainTable);
    closeOnEscape(card, ui.pbLibraryCancelRename);
    auto *dialog = new QVBoxLayout(card);
    dialog->setContentsMargins(24, 22, 24, 22);
    dialog->setSpacing(14);
    ui.labelLibrarySetNewFileName->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    ui.labelLibrarySetNewFileName->setProperty("modern", "section");
    ui.plainTextLibrarySetNewName->setMaximumHeight(96);
    setRole(ui.pbLibrarySetNewFileName, Role::Primary);
    setRole(ui.pbLibraryCancelRename, Role::Secondary);
    ui.labelLibrarySetNewFileName->setWordWrap(true);
    dialog->addWidget(ui.labelLibrarySetNewFileName);
    dialog->addWidget(ui.plainTextLibrarySetNewName);
    auto *dialogActions = new QHBoxLayout;
    dialog->addLayout(dialogActions);
    dialogActions->addStretch();
    dialogActions->addWidget(ui.pbLibraryCancelRename);
    dialogActions->addWidget(ui.pbLibrarySetNewFileName);
}
