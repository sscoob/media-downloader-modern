/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"
#include "extras.h"
#include "version.h"

#include "ui_mainwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QIntValidator>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QRadialGradient>
#include <QRadioButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTabBar>
#include <QUrl>

namespace {
// Reads the real tab title so that a language change shows up on its own.
class SectionItem final : public QListWidgetItem
{
public:
    SectionItem(QTabWidget *tabs, int index, QListWidget *list)
        : QListWidgetItem(list), tabs(tabs), index(index) {}
    QVariant data(int role) const override
    {
        if (tabs && (role == Qt::DisplayRole || role == Qt::ToolTipRole))
            return plain(tabs->tabText(index));
        return QListWidgetItem::data(role);
    }
private:
    static QString plain(const QString &e)
    {
        struct SectionTitle {
            const char *source;
            const char *friendly;
        };
        static const SectionTitle kTitles[] = {
            {"General Options",  QT_TRANSLATE_NOOP("QObject", "General")},
            {"Engine's Options", QT_TRANSLATE_NOOP("QObject", "Engines")},
            {"Preset Options",   QT_TRANSLATE_NOOP("QObject", "Presets")},
            {"Extensions",       QT_TRANSLATE_NOOP("QObject", "Extensions")},
            {"Url Manager",      QT_TRANSLATE_NOOP("QObject", "Link rules")},
            {"Proxy Settings",   QT_TRANSLATE_NOOP("QObject", "Proxy")},
            {"UI Scale",         QT_TRANSLATE_NOOP("QObject", "Size")}
        };
        for (const auto &entry : kTitles) {
            if (e == QLatin1String(entry.source))
                return QObject::tr(entry.friendly);
        }
        return e;
    }
    QPointer<QTabWidget> tabs;
    int index;
};

// The background of the current section glides to the next one.
class SectionList final : public QListWidget
{
public:
    explicit SectionList(QWidget *parent) : QListWidget(parent)
    {
        marker = new modern::Ease(this, modern::steady, [this]() { viewport()->update(); });
        QObject::connect(this, &QListWidget::currentRowChanged, this, [this](int row) {
            auto *it = item(row);
            if (!it)
                return;
            const auto y = visualItemRect(it).top() + verticalOffset();
            if (isVisible())
                marker->to(y);
            else
                marker->set(y);
        });
    }
protected:
    void paintEvent(QPaintEvent *e) override
    {
        if (auto *i = currentItem()) {
            const auto r = visualItemRect(i);
            if (!marker->running()) // rows move when the language or the size changes
                marker->set(r.top() + verticalOffset(), false);
            QPainter p(viewport());
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(modern::tokens().hover);
            p.drawRoundedRect(QRectF(0, marker->value() - verticalOffset(), viewport()->width(), r.height()), 10, 10);
        }
        QListWidget::paintEvent(e);
    }
private:
    modern::Ease *marker;
};

QVBoxLayout *scrollPage(QWidget *page)
{
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setSpacing(14);
    layout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    QPointer<QWidget> contentPtr(content);
    auto syncMargins = [contentPtr, layout]() {
        if (!contentPtr)
            return;
        if (contentPtr->isRightToLeft())
            layout->setContentsMargins(10, 0, 0, 0);
        else
            layout->setContentsMargins(0, 0, 10, 0);
    };
    syncMargins();
    new modern::Watch(content, {QEvent::LayoutDirectionChange}, syncMargins);
    return layout;
}

QVBoxLayout *group(QVBoxLayout *page, const QString &title)
{
    auto *frame = modern::card(page->parentWidget());
    page->addWidget(frame);
    auto *box = new QVBoxLayout(frame);
    box->setContentsMargins(20, 16, 20, 18);
    box->setSpacing(14);
    auto *heading = new QLabel(title, frame);
    heading->setProperty("modern", "section");
    box->addWidget(heading);
    return box;
}

// Label and short help on the left, the control on the right. Always the same columns.
void setting(QVBoxLayout *box, QLabel *label, const QString &help, QList<QWidget *> controls)
{
    auto *line = new QHBoxLayout;
    line->setSpacing(12);
    auto *left = new QVBoxLayout;
    left->setSpacing(2);
    label->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    label->setWordWrap(true);
    left->addStretch();
    left->addWidget(label);
    if (!help.isEmpty())
        left->addWidget(modern::caption(help, box->parentWidget()));
    left->addStretch();
    line->addLayout(left, 2);
    auto *right = new QHBoxLayout;
    right->setSpacing(6);
    for (int i = 0; i < controls.size(); ++i) {
        if (i == 0)
            controls[i]->setMinimumWidth(0);
        else
            controls[i]->setProperty("modernInline", true);
        right->addWidget(controls[i], i == 0 ? 1 : 0);
    }
    line->addLayout(right, 3);
    box->addLayout(line);
}

void buttons(QVBoxLayout *box, QList<QWidget *> widgets)
{
    auto *line = new QHBoxLayout;
    line->setSpacing(8);
    line->addStretch();
    for (auto *w : widgets)
        line->addWidget(w);
    box->addLayout(line);
}

void table(QVBoxLayout *box, QTableWidget *widget)
{
    modern::styleTable(widget, 40);
    modern::installPlainRows(widget);
    // Rows measured before the columns had their width cut their text
    auto scheduleResize = modern::later(widget, 60, [widget]() { widget->resizeRowsToContents(); });
    new modern::Watch(widget, {QEvent::Show, QEvent::Resize}, scheduleResize);
    modern::onTableChange(widget, widget, scheduleResize);
    widget->setMinimumHeight(220);
    box->addWidget(widget, 1);
}

QVBoxLayout *dialog(QWidget *page, QWidget *trigger, QAbstractButton *cancel)
{
    auto *card = modern::overlay(page, trigger);
    modern::closeOnEscape(card, cancel);
    auto *m = new QVBoxLayout(card);
    m->setContentsMargins(24, 22, 24, 22);
    m->setSpacing(14);
    return m;
}

void buildGeneralTab(Ui::MainWindow &u, const modern::ShellActions &actions)
{
    auto *general = scrollPage(u.tabWidgetConfigureGeneralOptions);
    auto *box = group(general, QObject::tr("Downloads"));
    modern::relabel(u.labelConfigureDownloadPath, "Download Path", QObject::tr("Save to"));
    modern::relabel(u.labelMaximumConcurrentDownloads, "Maximum Concurrent Downloads", QObject::tr("Downloads at the same time"));
    modern::relabel(u.labelActionsAtStartup, "Actions At Startup", QObject::tr("When the app starts"));
    modern::relabel(u.cbConfigureShowMetaDataInBatchDownloader, "Show MetaData In Batch Downloader", QObject::tr("Show titles and thumbnails in Batch"));
    modern::relabel(u.cbconfigureAutoDownload, "Auto Download Added Entries In Batch Downloader", QObject::tr("Start downloading as soon as a link is added to Batch"));
    modern::relabel(u.cbAutoSaveNotDownloadedMedia, "Auto Save List Of Not Downloaded Media", QObject::tr("Remember unfinished downloads"));
    modern::relabel(u.cbAutoHideDownloadCompleted, "Auto Hide Downloads When Completed", QObject::tr("Hide finished downloads"));
    modern::relabel(u.cbUseArchiveFile, "Use Internal Archive File", QObject::tr("Skip things that were downloaded before"));

    // Opens what the box says, also before it was saved
    auto *openPath = new QPushButton(QObject::tr("Open"), box->parentWidget());
    modern::setRole(openPath, modern::Role::Ghost);
    openPath->setToolTip(QObject::tr("Open this folder"));
    QPointer<QLineEdit> pathEdit(u.lineEditConfigureDownloadPath);
    QObject::connect(openPath, &QPushButton::clicked, openPath, [pathEdit]() {
        if (!pathEdit)
            return;
        const auto path = pathEdit->text().trimmed();
        if (!path.isEmpty() && QDir(path).exists())
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        else
            modern::toast(QObject::tr("This folder does not exist yet"));
    });
    setting(box, u.labelConfigureDownloadPath, QString(), {u.lineEditConfigureDownloadPath, u.pbConfigureDownloadPath, openPath});

    auto *diskFree = modern::caption(QString(), box->parentWidget());
    diskFree->hide();
    box->addWidget(diskFree);
    QPointer<QLabel> freeLabel(diskFree);
    auto updateDiskFree = [pathEdit, freeLabel]() {
        if (!pathEdit || !freeLabel)
            return;
        const auto path = pathEdit->text().trimmed();
        if (path.isEmpty()) {
            freeLabel->hide();
            return;
        }
        const QStorageInfo info(path);
        if (!info.isValid() || !info.isReady() || info.bytesAvailable() < 0) {
            freeLabel->hide();
            return;
        }
        const qint64 freeBytes = info.bytesAvailable();
        freeLabel->setText(QObject::tr("%1 free").arg(modern::formatByteSize(freeBytes)));
        const auto &t = modern::tokens();
        const QColor c = freeBytes < qint64(1024) * 1024 * 1024 ? t.danger : t.muted;
        freeLabel->setStyleSheet(QStringLiteral("color: %1;").arg(c.name()));
        freeLabel->show();
    };
    updateDiskFree();
    QObject::connect(u.lineEditConfigureDownloadPath, &QLineEdit::textChanged, diskFree, updateDiskFree);
    new modern::Watch(u.tabWidgetConfigureGeneralOptions, {QEvent::Show}, updateDiskFree);
    modern::onThemeChanged(diskFree, updateDiskFree);

    u.lineEditConfigureMaximuConcurrentDownloads->setValidator(new QIntValidator(1, 32, u.lineEditConfigureMaximuConcurrentDownloads));
    setting(box, u.labelMaximumConcurrentDownloads, QString(), {u.lineEditConfigureMaximuConcurrentDownloads});
    box->addWidget(u.cbConfigureShowMetaDataInBatchDownloader);
    box->addWidget(u.cbconfigureAutoDownload);
    box->addWidget(u.cbAutoSaveNotDownloadedMedia);
    box->addWidget(u.cbAutoHideDownloadCompleted);
    box->addWidget(u.cbUseArchiveFile);

    auto *rememberHistory = new QCheckBox(QObject::tr("Remember recent downloads"), box->parentWidget());
    rememberHistory->setChecked(actions.saveHistoryEnabled ? actions.saveHistoryEnabled() : true);
    if (actions.setSaveHistoryEnabled) {
        auto setHistory = actions.setSaveHistoryEnabled;
        QObject::connect(rememberHistory, &QCheckBox::toggled, rememberHistory, [setHistory](bool checked) {
            setHistory(checked);
        });
    }
    box->addWidget(rememberHistory);

    box = group(general, QObject::tr("Look"));
    modern::relabel(u.labelConfigureTheme, "Theme(Need A Restart)", QObject::tr("Theme"));
    modern::relabel(u.labelConfigureLanguage, "Select Language", QObject::tr("Language"));
    modern::relabel(u.cbShowTrayIcon, "Show Tray Icon", QObject::tr("Keep running in the system tray"));
    setting(box, u.labelConfigureTheme, QObject::tr("Changes apply right away"), {u.comboBoxConfigureDarkTheme, u.pbOpenThemeFolder});
    setting(box, u.labelConfigureLanguage, QString(), {u.cbConfigureLanguage});
    auto *smooth = new QCheckBox(QObject::tr("Smooth animations"), box->parentWidget());
    smooth->setChecked(modern::motionEnabled());
    QObject::connect(smooth, &QCheckBox::toggled, [](bool e) { modern::toggleMotion(e); });
    box->addWidget(smooth);
    box->addWidget(u.cbShowTrayIcon);

    box = group(general, QObject::tr("Notifications"));
    modern::relabel(u.cbConfigureNotifyWhenDownloadComplete, "Notify When Download Completes", QObject::tr("Tell me when a download finishes"));
    modern::relabel(u.cbConfigureNotifyWhenAllDownloadCompltes, "Notify When All Downloads Complete", QObject::tr("Tell me when everything is finished"));
    box->addWidget(u.cbConfigureNotifyWhenDownloadComplete);
    box->addWidget(u.cbConfigureNotifyWhenAllDownloadCompltes);

    box = group(general, QObject::tr("Startup and tools"));
    modern::relabel(u.cbConfigureUseSystemEngine, "Use Extension From System If Available", QObject::tr("Use extensions already installed on this computer"));
    modern::relabel(u.cbConfigureUseSystemSupportingEngine, "Use Deno From System If Available", QObject::tr("Use Deno already installed on this computer"));
    setting(box, u.labelActionsAtStartup, QString(), {u.comboBoxActionsWhenStarting});
    box->addWidget(u.cbConfigureUseSystemEngine);
    box->addWidget(u.cbConfigureUseSystemSupportingEngine);

    auto *openConfig = new QPushButton(QObject::tr("Open config folder"), box->parentWidget());
    modern::setRole(openConfig, modern::Role::Secondary, "folder-open");
    if (actions.openConfigFolder) {
        auto openCfg = actions.openConfigFolder;
        QObject::connect(openConfig, &QPushButton::clicked, openConfig, [openCfg]() {
            openCfg();
        });
    } else {
        openConfig->setEnabled(false);
    }
    box->addWidget(openConfig);
}

void buildEnginesTab(Ui::MainWindow &u)
{
    auto *engine = scrollPage(u.EngineDefaultOptions);
    auto *box = group(engine, QObject::tr("Engine"));
    modern::relabel(u.labelConfigureEngines, "Engine's Name", QObject::tr("Engine"));
    setting(box, u.labelConfigureEngines, QString(), {u.cbConfigureEngines});
    setting(box, u.labelConfigureTextEncoding, QString(), {u.lineEditConfigureTextEncoding, u.cbDenoEnableAutoDownload});
    setting(box, u.labelPathToCookieFile, QString(), {u.lineEditConfigureCookieBrowserName, u.pbConfigureSetPathToCookieFile, u.cbCookieSource});

    auto *cookieStatus = modern::caption(QString(), box->parentWidget());
    cookieStatus->hide();
    box->addWidget(cookieStatus);
    QPointer<QLineEdit> cookieEdit(u.lineEditConfigureCookieBrowserName);
    QPointer<QCheckBox> cookieIsBrowser(u.cbCookieSource);
    QPointer<QLabel> cookieLabel(cookieStatus);
    auto updateCookieStatus = [cookieEdit, cookieIsBrowser, cookieLabel]() {
        if (!cookieEdit || !cookieLabel)
            return;
        const auto path = cookieEdit->text().trimmed();
        if (!cookieEdit->isEnabled() || (cookieIsBrowser && cookieIsBrowser->isChecked()) || path.isEmpty()) {
            cookieLabel->hide();
            return;
        }
        const bool found = QFileInfo::exists(path);
        cookieLabel->setText(found ? QObject::tr("Cookie file found") : QObject::tr("Cookie file not found"));
        const auto &t = modern::tokens();
        const QColor c = found ? t.muted : t.danger;
        cookieLabel->setStyleSheet(QStringLiteral("color: %1;").arg(c.name()));
        cookieLabel->show();
    };
    updateCookieStatus();
    QObject::connect(u.lineEditConfigureCookieBrowserName, &QLineEdit::textChanged, cookieStatus, updateCookieStatus);
    QObject::connect(u.cbCookieSource, &QCheckBox::toggled, cookieStatus, updateCookieStatus);
    new modern::Watch(u.lineEditConfigureCookieBrowserName, {QEvent::EnabledChange}, updateCookieStatus);
    new modern::Watch(u.EngineDefaultOptions, {QEvent::Show}, updateCookieStatus);
    modern::onThemeChanged(cookieStatus, updateCookieStatus);

    box = group(engine, QObject::tr("Default download options"));
    modern::relabel(u.labelConfigureOptionsToAdd, "Options To Add", QObject::tr("New options"));
    modern::relabel(u.pbConfigureEngineDefaultOptions, "Set Defaults", QObject::tr("Reset to defaults"));
    table(box, u.tableWidgetEnginesDefaultOptions);
    setting(box, u.labelConfigureOptionsToAdd, QString(), {u.lineEditAddDefaultDownloadOption});
    buttons(box, {u.pbConfigureEngineDefaultOptions, u.pbAddDefaultDownloadOption});
}

void buildPresetsTab(Ui::MainWindow &u)
{
    auto *box = group(scrollPage(u.tabPresetOptions), QObject::tr("Download presets"));
    modern::relabel(u.labelConfugureUiName, "Ui Name", QObject::tr("Name"));
    modern::relabel(u.pbConfigureSetPresetDefaults, "Set Defaults", QObject::tr("Reset to defaults"));
    table(box, u.tableWidgetConfigurePresetOptions);
    setting(box, u.labelConfugureWebSite, QString(), {u.lineEditConfigureWebsite});
    setting(box, u.labelConfugureUiName, QString(), {u.lineEditConfigureUiName});
    setting(box, u.labelConfigureOptionsPresetOptiions, QString(), {u.lineEditConfigurePresetOptions});
    buttons(box, {u.pbConfigureSetPresetDefaults, u.pbConfigureAddToPresetList});
}

void buildExtensionsTab(Ui::MainWindow &u)
{
    auto *extensions = scrollPage(u.tabWidgetConfigureExtensions);
    auto *box = group(extensions, QObject::tr("Extensions"));
    box->addWidget(modern::caption(QObject::tr("Extensions add support for more websites and tools."), box->parentWidget()));
    modern::setRole(u.pbConfigureAddAPlugin, modern::Role::Secondary, "plus");
    modern::setRole(u.pbConfigureUpdateExtensions, modern::Role::Secondary, "refresh-cw");
    modern::setRole(u.pbConfigureRemoveAPlugin, modern::Role::Danger, "trash-2");
    modern::setRole(u.pbOpenBinFolder, modern::Role::Secondary, "folder-open");
    modern::setRole(u.pbOpenExtensionFolder, modern::Role::Secondary, "folder-open");
    for (auto *it : {u.pbConfigureAddAPlugin, u.pbConfigureUpdateExtensions, u.pbConfigureRemoveAPlugin})
        box->addWidget(it);
    box = group(extensions, QObject::tr("Folders"));
    box->addWidget(u.pbOpenBinFolder);
    box->addWidget(u.pbOpenExtensionFolder);
}

void buildUrlRulesTab(Ui::MainWindow &u)
{
    auto *box = group(scrollPage(u.UrlManager), QObject::tr("Link rules"));
    u.label_3->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.label_3->setProperty("modern", "caption");
    u.label_3->setWordWrap(true);
    modern::relabel(u.label_3, "Set What Url Should Be Managed By What Engine", QObject::tr("Choose which engine handles which links"));
    modern::relabel(u.label_4, "Url Filter", QObject::tr("Link contains"));
    modern::relabel(u.labelConfigureEngines_2, "Engine's Name", QObject::tr("Engine"));
    box->addWidget(u.label_3);
    table(box, u.tableWidgetConfigureUrl);
    setting(box, u.label_4, QString(), {u.lineEditConfigureManageUrl});
    setting(box, u.labelConfigureEngines_2, QString(), {u.cbConfigureEnginesUrlManager});
    setting(box, u.label_5, QString(), {u.lineEditConfigureManageOptions});
    buttons(box, {u.pbConfigureManageUrl});
}

void buildProxyTab(Ui::MainWindow &u)
{
    auto *box = group(scrollPage(u.tabProxySettings), QObject::tr("Proxy"));
    box->addWidget(u.rbNoProxy);
    box->addWidget(u.rbUseSystemProxy);
    box->addWidget(u.rbGetFromEnv);
    box->addWidget(u.rbUseManualProxy);
    u.labelProxy->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelProxy->setProperty("modern", "caption");
    u.labelProxy->setWordWrap(true);
    box->addWidget(u.labelProxy);
    box->addWidget(u.lineEditCustormProxyAddress);
}

void buildScaleTab(Ui::MainWindow &u)
{
    auto *box = group(scrollPage(u.tabUiScale), QObject::tr("Size of text and buttons"));
    for (auto *it : {u.labelUIScaleCurrentValue, u.labelUIScale})
        it->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelUIScale->setProperty("modern", "caption");
    modern::relabel(u.labelUIScale, "A Restart Is Required After Every Change", QObject::tr("Restart the app after every change"));
    box->addWidget(u.labelUIScaleCurrentValue);
    box->addWidget(u.labelUIScale);
    buttons(box, {u.pbConfigureScaleReset, u.pbConfigureScaleDown, u.pbConfigureScaleUp});
}

void buildSettingsOverlays(Ui::MainWindow &u)
{
    auto *edit = dialog(u.EngineDefaultOptions, u.labelEditConfigOptions, u.pbConfigureSaveEditOptionCancel);
    modern::setRole(u.pbConfigureSaveEditOption, modern::Role::Primary);
    modern::setRole(u.pbConfigureSaveEditOptionCancel, modern::Role::Secondary);
    edit->addWidget(u.textEditConfigureEditOption);
    buttons(edit, {u.pbConfigureSaveEditOptionCancel, u.pbConfigureSaveEditOption});

    auto *reset = dialog(u.tabPresetOptions, u.labelBaseConfirmResetPreset, u.pbConfigureConfirmResetNo);
    modern::setRole(u.pbConfigureConfirmResetYes, modern::Role::Primary);
    modern::setRole(u.pbConfigureConfirmResetNo, modern::Role::Secondary);
    u.labelBaseConfirmResetPresetText->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelBaseConfirmResetPresetText->setWordWrap(true);
    reset->addWidget(u.labelBaseConfirmResetPresetText);
    buttons(reset, {u.pbConfigureConfirmResetNo, u.pbConfigureConfirmResetYes});

    u.pbConfigureQuit->hide();
}

void applyCompactPolicies(Ui::MainWindow &u)
{
    // Prevent long switch/radio labels and wide combo boxes from forcing Settings cards wider than the scroll viewport at 780px
    for (auto *b : u.tabWidgetConfigure->findChildren<QAbstractButton *>()) {
        if (b->property("modernInline").toBool())
            continue;
        if (qobject_cast<QCheckBox *>(b) || qobject_cast<QRadioButton *>(b))
            b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    for (auto *cb : u.tabWidgetConfigure->findChildren<QComboBox *>()) {
        cb->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        cb->setMinimumContentsLength(6);
        cb->setMinimumWidth(0);
        cb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    for (auto *le : u.tabWidgetConfigure->findChildren<QLineEdit *>()) {
        le->setMinimumWidth(0);
        le->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    for (auto *lb : u.tabWidgetConfigure->findChildren<QLabel *>()) {
        lb->setMinimumWidth(0);
    }
}

bool sectionMatchesQuery(QWidget *sectionPage, const QString &sectionTitle, const QString &query)
{
    if (sectionTitle.contains(query, Qt::CaseInsensitive))
        return true;
    for (auto *lb : sectionPage->findChildren<QLabel *>()) {
        if (lb->text().contains(query, Qt::CaseInsensitive))
            return true;
    }
    for (auto *btn : sectionPage->findChildren<QAbstractButton *>()) {
        if (btn->text().contains(query, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

void wireSettingsSearch(QWidget *page, QTabWidget *tabs, SectionList *nav, QLineEdit *search)
{
    Q_UNUSED(page);
    QPointer<QTabWidget> tabsPtr(tabs);
    QPointer<SectionList> navPtr(nav);

    auto *clear = new QShortcut(QKeySequence(Qt::Key_Escape), search);
    clear->setContext(Qt::WidgetShortcut);
    QObject::connect(clear, &QShortcut::activated, search, &QLineEdit::clear);

    QObject::connect(search, &QLineEdit::textChanged, nav, [tabsPtr, navPtr](const QString &raw) {
        if (!tabsPtr || !navPtr)
            return;
        const auto query = raw.trimmed();
        int firstMatch = -1;
        bool currentMatches = false;
        for (int i = 0; i < navPtr->count() && i < tabsPtr->count(); ++i) {
            auto *item = navPtr->item(i);
            if (!item)
                continue;
            const bool matched = query.isEmpty() || sectionMatchesQuery(tabsPtr->widget(i), item->text(), query);
            currentMatches |= matched && i == tabsPtr->currentIndex();
            if (item->flags().testFlag(Qt::ItemIsEnabled) != matched)
                item->setFlags(item->flags().setFlag(Qt::ItemIsEnabled, matched));
            if (matched && firstMatch < 0)
                firstMatch = i;
        }
        if (!query.isEmpty() && firstMatch >= 0 && !currentMatches)
            tabsPtr->setCurrentIndex(firstMatch);
    });
}

void wireUnsavedIndicator(Ui::MainWindow &u, QLabel *unsaved)
{
    QPointer<QLabel> labelPtr(unsaved);
    auto markDirty = [labelPtr]() {
        if (labelPtr)
            labelPtr->show();
    };

    for (auto *le : {u.lineEditConfigureDownloadPath,
                     u.lineEditConfigureMaximuConcurrentDownloads,
                     u.lineEditConfigureTextEncoding,
                     u.lineEditConfigureCookieBrowserName,
                     u.lineEditCustormProxyAddress}) {
        QObject::connect(le, &QLineEdit::textEdited, unsaved, markDirty);
    }

    for (QAbstractButton *btn : {static_cast<QAbstractButton *>(u.cbConfigureShowMetaDataInBatchDownloader),
                                 static_cast<QAbstractButton *>(u.cbconfigureAutoDownload),
                                 static_cast<QAbstractButton *>(u.cbAutoSaveNotDownloadedMedia),
                                 static_cast<QAbstractButton *>(u.cbAutoHideDownloadCompleted),
                                 static_cast<QAbstractButton *>(u.cbUseArchiveFile),
                                 static_cast<QAbstractButton *>(u.cbConfigureNotifyWhenDownloadComplete),
                                 static_cast<QAbstractButton *>(u.cbConfigureNotifyWhenAllDownloadCompltes),
                                 static_cast<QAbstractButton *>(u.cbConfigureUseSystemEngine),
                                 static_cast<QAbstractButton *>(u.cbConfigureUseSystemSupportingEngine),
                                 static_cast<QAbstractButton *>(u.cbDenoEnableAutoDownload),
                                 static_cast<QAbstractButton *>(u.cbCookieSource),
                                 static_cast<QAbstractButton *>(u.rbNoProxy),
                                 static_cast<QAbstractButton *>(u.rbUseSystemProxy),
                                 static_cast<QAbstractButton *>(u.rbGetFromEnv),
                                 static_cast<QAbstractButton *>(u.rbUseManualProxy)}) {
        QObject::connect(btn, &QAbstractButton::clicked, unsaved, markDirty);
    }

    QObject::connect(u.pbConfigureSave, &QPushButton::clicked, unsaved, [labelPtr]() {
        if (labelPtr)
            labelPtr->hide();
    });
}
}

void modern::buildSettingsPage(Ui::MainWindow &u)
{
    buildSettingsPage(u, ShellActions{});
}

void modern::buildSettingsPage(Ui::MainWindow &u, const ShellActions &actions)
{
    auto *outer = pageLayout(u.tabConfigure);
    auto *top = new QHBoxLayout;
    top->addWidget(heading(QObject::tr("Settings"), u.tabConfigure), 1);
    auto *unsaved = caption(QObject::tr("Unsaved changes"), u.tabConfigure);
    unsaved->hide();
    top->addWidget(unsaved);
    top->addWidget(u.pbConfigureSave);
    outer->addLayout(top);
    outer->addSpacing(4);

    auto *body = new QHBoxLayout;
    body->setSpacing(20);
    auto *tabs = u.tabWidgetConfigure;

    auto *navColumn = new QVBoxLayout;
    navColumn->setSpacing(8);
    auto *search = new QLineEdit(u.tabConfigure);
    search->setPlaceholderText(QObject::tr("Find a setting"));
    search->setClearButtonEnabled(true);
    search->setAccessibleName(search->placeholderText());
    search->setProperty("modernSearch", true);
    search->setFixedWidth(160);

    auto *nav = new SectionList(u.tabConfigure);
    QPointer<SectionList> navPtr(nav);
    auto styleNav = [navPtr]() {
        if (!navPtr)
            return;
        const auto &cur = tokens();
        navPtr->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: 0; }"
            "QListWidget::item { padding: 10px 12px; border-radius: 10px; color: %2; }"
            "QListWidget::item:hover { color: %1; }"
            "QListWidget::item:selected { background: transparent; color: %1; }"
            "QListWidget::item:disabled { color: %3; }")
            .arg(cur.text.name(), cur.muted.name(), cur.disabled.name()));
    };
    styleNav();
    onThemeChanged(nav, styleNav);
    new Watch(nav, {QEvent::LanguageChange}, [navPtr]() {
        if (!navPtr)
            return;
        navPtr->doItemsLayout();
        navPtr->viewport()->update();
    });
    nav->setFixedWidth(160);
    nav->setTextElideMode(Qt::ElideNone);
    nav->setWordWrap(true);
    nav->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    nav->setFrameShape(QFrame::NoFrame);
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setAccessibleName(QObject::tr("Settings sections"));
    for (int i = 0; i < tabs->count(); ++i)
        new SectionItem(tabs, i, nav);
    nav->setCurrentRow(tabs->currentIndex());

    QPointer<QTabWidget> tabsPtr(tabs);
    // Screen readers select items without making them current
    QObject::connect(nav, &QListWidget::itemSelectionChanged, tabs, [navPtr, tabsPtr]() {
        if (!navPtr || !tabsPtr)
            return;
        const auto items = navPtr->selectedItems();
        if (!items.isEmpty())
            tabsPtr->setCurrentIndex(navPtr->row(items.first()));
    });
    QObject::connect(tabs, &QTabWidget::currentChanged, nav, [navPtr](int i) {
        if (navPtr)
            navPtr->setCurrentRow(i);
    });
    tabs->tabBar()->hide();
    tabs->setDocumentMode(true);
    outer->addLayout(body, 1);
    navColumn->addWidget(search);
    navColumn->addWidget(nav, 1);
    body->addLayout(navColumn);
    body->addWidget(tabs, 1);

    setRole(u.pbOpenThemeFolder, Role::Icon, "folder-open");
    setRole(u.pbConfigureDownloadPath, Role::Icon, "folder-open");
    setRole(u.pbConfigureSetPathToCookieFile, Role::Icon, "cookie");
    setRole(u.pbConfigureSave, Role::Primary, "save");
    QObject::connect(u.pbConfigureSave, &QPushButton::clicked, u.pbConfigureSave, []() {
        toast(QObject::tr("Settings saved"));
    });

    // Ctrl+S saves only while Settings is on screen
    auto *save = new QShortcut(QKeySequence::Save, u.tabConfigure);
    save->setContext(Qt::WindowShortcut);
    QPointer<QWidget> configurePage(u.tabConfigure);
    QPointer<QPushButton> saveButton(u.pbConfigureSave);
    QObject::connect(save, &QShortcut::activated, u.pbConfigureSave, [configurePage, saveButton]() {
        if (!configurePage || !saveButton)
            return;
        if (configurePage->isVisible() && saveButton->isEnabled() && !hasActiveOverlay(configurePage->window()))
            saveButton->click();
    });

    buildGeneralTab(u, actions);
    buildEnginesTab(u);
    buildPresetsTab(u);
    buildExtensionsTab(u);
    buildUrlRulesTab(u);
    buildProxyTab(u);
    buildScaleTab(u);
    buildSettingsOverlays(u);
    applyCompactPolicies(u);
    wireSettingsSearch(u.tabConfigure, tabs, nav, search);
    wireUnsavedIndicator(u, unsaved);
}

void modern::buildAboutPage(Ui::MainWindow &u)
{
    buildAboutPage(u, ShellActions{});
}

void modern::buildAboutPage(Ui::MainWindow &u, const ShellActions &)
{
    class AboutLogo : public QWidget
    {
    public:
        explicit AboutLogo(QWidget *parent) : QWidget(parent)
        {
            setFixedSize(76, 76);
            onThemeChanged(this, [this]() { update(); });
        }
    protected:
        void paintEvent(QPaintEvent *) override
        {
            const auto &t = tokens();
            const QPointF c = QRectF(rect()).center();

            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::SmoothPixmapTransform);

            QRadialGradient aura(c, 38.0);
            QColor glow = t.accent;
            glow.setAlpha(t.dark ? 54 : 36);
            aura.setColorAt(0.0, glow);
            glow.setAlpha(0);
            aura.setColorAt(1.0, glow);
            p.setPen(Qt::NoPen);
            p.setBrush(aura);
            p.drawEllipse(rect());

            const QPixmap pm = QIcon(QStringLiteral(":/media-downloader.png")).pixmap(48, 48);
            p.drawPixmap(QPointF(c.x() - 24.0, c.y() - 24.0), pm);
        }
    };

    auto *box = pageLayout(u.tabAbout);

    auto *center = new QHBoxLayout;
    center->addStretch(1);

    auto *colWidget = new QWidget(u.tabAbout);
    colWidget->setMaximumWidth(740);
    auto *col = new QVBoxLayout(colWidget);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(14);

    // Editorial Hero Card
    auto *heroCard = card(colWidget);
    auto *heroLay = new QVBoxLayout(heroCard);
    heroLay->setContentsMargins(28, 26, 28, 24);
    heroLay->setSpacing(10);

    auto *logoRow = new QHBoxLayout;
    logoRow->addStretch(1);
    logoRow->addWidget(new AboutLogo(heroCard));
    logoRow->addStretch(1);
    heroLay->addLayout(logoRow);

    QString appVersion = QStringLiteral(VERSION);
    appVersion.remove(QStringLiteral(".git_tag"));

    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(10);
    titleRow->addStretch(1);
    auto *title = heading(QStringLiteral("Media Downloader Modern"), heroCard);
    title->setWordWrap(false);
    auto *verPill = new QLabel(QStringLiteral("v") + appVersion, heroCard);
    verPill->setProperty("modern", "accentPill");
    verPill->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    titleRow->addWidget(title);
    titleRow->addWidget(verPill, 0, Qt::AlignVCenter);
    titleRow->addStretch(1);
    heroLay->addLayout(titleRow);

    auto *sub = caption(QObject::tr("A clean, fast desktop frontend for yt-dlp and friends"), heroCard);
    sub->setAlignment(Qt::AlignCenter);
    heroLay->addWidget(sub);

    heroLay->addSpacing(6);

    auto *actionsRow = new QHBoxLayout;
    actionsRow->setSpacing(8);
    actionsRow->addStretch(1);

    auto *ghBtn = new QPushButton(QStringLiteral("GitHub"), heroCard);
    setRole(ghBtn, Role::Secondary, QStringLiteral("external-link"));
    QObject::connect(ghBtn, &QPushButton::clicked, heroCard, []() {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/sscoob/media-downloader-modern")));
    });

    auto *copyInfoBtn = new QPushButton(QObject::tr("Copy system info"), heroCard);
    setRole(copyInfoBtn, Role::Secondary, QStringLiteral("copy"));
    QObject::connect(copyInfoBtn, &QPushButton::clicked, heroCard, [appVersion]() {
        const QString info = QStringLiteral(
            "Media Downloader Modern %1\nQt %2\nOS: %3 (%4)\nTheme: %5")
            .arg(appVersion,
                 QString::fromLatin1(qVersion()),
                 QSysInfo::prettyProductName(),
                 QSysInfo::currentCpuArchitecture(),
                 tokens().dark ? QStringLiteral("Dark") : QStringLiteral("Light"));
        QApplication::clipboard()->setText(info);
        toast(QObject::tr("System info copied"));
    });

    auto *shortcutsBtn = new QPushButton(QObject::tr("Shortcuts"), heroCard);
    setRole(shortcutsBtn, Role::Ghost, QStringLiteral("command"));
    QPointer<QWidget> tabAboutPtr(u.tabAbout);
    QObject::connect(shortcutsBtn, &QPushButton::clicked, heroCard, [tabAboutPtr]() {
        if (tabAboutPtr)
            toggleShortcuts(tabAboutPtr->window());
    });

    actionsRow->addWidget(ghBtn);
    actionsRow->addWidget(copyInfoBtn);
    actionsRow->addWidget(shortcutsBtn);
    actionsRow->addStretch(1);
    heroLay->addLayout(actionsRow);

    col->addWidget(heroCard);

    // Compact 4-tile environment diagnostics strip
    auto *specRow = new QHBoxLayout;
    specRow->setSpacing(10);

    auto addSpec = [colWidget, specRow](const QString &k, const QString &v, const QString &tip = QString()) {
        auto *tile = card(colWidget);
        auto *tl = new QVBoxLayout(tile);
        tl->setContentsMargins(16, 12, 16, 12);
        tl->setSpacing(2);
        auto *kl = caption(k, tile);
        kl->setWordWrap(false);
        auto *vl = new QLabel(v, tile);
        vl->setProperty("modern", "section");
        vl->setWordWrap(false);
        vl->setTextFormat(Qt::PlainText);
        if (!tip.isEmpty())
            vl->setToolTip(tip);
        tl->addWidget(kl);
        tl->addWidget(vl);
        specRow->addWidget(tile, 1);
    };

    const QString fullOs = QSysInfo::prettyProductName();
    const QString shortOs = fullOs.section(QLatin1Char(' '), 0, 1);
    addSpec(QObject::tr("Version"), appVersion);
    addSpec(QStringLiteral("Qt"), QString::fromLatin1(qVersion()));
    addSpec(QObject::tr("Platform"), shortOs.isEmpty() ? fullOs : shortOs, fullOs);
    addSpec(QObject::tr("License"), QStringLiteral("GPLv2+"));
    col->addLayout(specRow);

    // Credits & license card (no ugly edit focus border on QTextBrowser)
    auto *creditsCard = card(colWidget);
    auto *creditsLay = new QVBoxLayout(creditsCard);
    creditsLay->setContentsMargins(20, 16, 20, 16);
    creditsLay->setSpacing(8);
    auto *creditsTitle = new QLabel(QObject::tr("Credits & license"), creditsCard);
    creditsTitle->setProperty("modern", "section");
    creditsLay->addWidget(creditsTitle);
    u.textBrowser->setFrameShape(QFrame::NoFrame);
    u.textBrowser->setFocusPolicy(Qt::NoFocus);
    creditsLay->addWidget(u.textBrowser, 1);
    col->addWidget(creditsCard, 1);

    center->addWidget(colWidget, 10);
    center->addStretch(1);
    box->addLayout(center, 1);
}
