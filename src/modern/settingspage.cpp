/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include "ui_mainwindow.h"

#include <QListWidget>
#include <QScrollArea>
#include <QTabBar>

namespace {
// Reads the real tab title so that a language change shows up on its own.
class SectionItem final : public QListWidgetItem
{
public:
    SectionItem(QTabWidget *tabs, int index, QListWidget *list)
        : QListWidgetItem(list), tabs(tabs), index(index) {}
    QVariant data(int role) const override
    {
        if (role == Qt::DisplayRole || role == Qt::ToolTipRole)
            return plain(tabs->tabText(index));
        return QListWidgetItem::data(role);
    }
private:
    static QString plain(const QString &e)
    {
        static const char *names[][2] = { { "General Options", "General" },
                                          { "Engine's Options", "Engines" },
                                          { "Preset Options", "Presets" },
                                          { "Url Manager", "Link rules" },
                                          { "Proxy Settings", "Proxy" },
                                          { "UI Scale", "Size" } };
        for (const auto &it : names)
            if (e == it[0])
                return it[1];
        return e;
    }
    QTabWidget *tabs;
    int index;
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
    layout->setContentsMargins(0, 0, 10, 0);
    layout->setSpacing(14);
    layout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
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
    for (int i = 0; i < controls.size(); ++i)
        right->addWidget(controls[i], i == 0 ? 1 : 0);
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
    widget->setMinimumHeight(220);
    box->addWidget(widget, 1);
}

QVBoxLayout *dialog(QWidget *page, QWidget *trigger)
{
    auto *m = new QVBoxLayout(modern::overlay(page, trigger));
    m->setContentsMargins(24, 22, 24, 22);
    m->setSpacing(14);
    return m;
}
}

void modern::buildSettingsPage(Ui::MainWindow &u)
{
    const auto &t = tokens();
    auto *outer = pageLayout(u.tabConfigure);
    auto *top = new QHBoxLayout;
    top->addWidget(heading(QObject::tr("Settings"), u.tabConfigure));
    top->addStretch();
    top->addWidget(u.pbConfigureSave);
    outer->addLayout(top);
    outer->addSpacing(4);

    auto *body = new QHBoxLayout;
    body->setSpacing(20);
    auto *tabs = u.tabWidgetConfigure;
    auto *nav = new QListWidget(u.tabConfigure);
    nav->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: 0; }"
        "QListWidget::item { padding: 10px 12px; border-radius: 10px; color: %3; }"
        "QListWidget::item:hover { color: %2; }"
        "QListWidget::item:selected { background: %1; color: %2; }")
        .arg(t.hover.name(), t.text.name(), t.muted.name()));
    nav->setFixedWidth(140);
    nav->setWordWrap(true);
    nav->setFrameShape(QFrame::NoFrame);
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setAccessibleName(QObject::tr("Settings sections"));
    for (int i = 0; i < tabs->count(); ++i)
        new SectionItem(tabs, i, nav);
    nav->setCurrentRow(tabs->currentIndex());
    // Screen readers select items without making them current
    QObject::connect(nav, &QListWidget::itemSelectionChanged, tabs, [nav, tabs]() {
        const auto items = nav->selectedItems();
        if (!items.isEmpty())
            tabs->setCurrentIndex(nav->row(items.first()));
    });
    QObject::connect(tabs, &QTabWidget::currentChanged, nav, [nav](int i){ nav->setCurrentRow(i); });
    tabs->tabBar()->hide();
    tabs->setDocumentMode(true);
    outer->addLayout(body, 1);
    body->addWidget(nav);
    body->addWidget(tabs, 1);

    setRole(u.pbOpenThemeFolder, Role::Icon, "folder-open");
    setRole(u.pbConfigureDownloadPath, Role::Icon, "folder-open");
    setRole(u.pbConfigureSetPathToCookieFile, Role::Icon, "cookie");
    setRole(u.pbConfigureSave, Role::Primary, "save");

    auto *general = scrollPage(u.tabWidgetConfigureGeneralOptions);
    auto *box = group(general, QObject::tr("Downloads"));
    relabel(u.labelConfigureDownloadPath, "Download Path", QObject::tr("Save to"));
    relabel(u.labelMaximumConcurrentDownloads, "Maximum Concurrent Downloads", QObject::tr("Downloads at the same time"));
    relabel(u.labelActionsAtStartup, "Actions At Startup", QObject::tr("When the app starts"));
    relabel(u.cbConfigureShowMetaDataInBatchDownloader, "Show MetaData In Batch Downloader", QObject::tr("Show titles and thumbnails in Batch"));
    relabel(u.cbconfigureAutoDownload, "Auto Download Added Entries In Batch Downloader", QObject::tr("Start downloading as soon as a link is added to Batch"));
    relabel(u.cbAutoSaveNotDownloadedMedia, "Auto Save List Of Not Downloaded Media", QObject::tr("Remember unfinished downloads"));
    relabel(u.cbAutoHideDownloadCompleted, "Auto Hide Downloads When Completed", QObject::tr("Hide finished downloads"));
    relabel(u.cbUseArchiveFile, "Use Internal Archive File", QObject::tr("Skip things that were downloaded before"));
    setting(box, u.labelConfigureDownloadPath, QString(), {u.lineEditConfigureDownloadPath, u.pbConfigureDownloadPath});
    setting(box, u.labelMaximumConcurrentDownloads, QString(), {u.lineEditConfigureMaximuConcurrentDownloads});
    box->addWidget(u.cbConfigureShowMetaDataInBatchDownloader);
    box->addWidget(u.cbconfigureAutoDownload);
    box->addWidget(u.cbAutoSaveNotDownloadedMedia);
    box->addWidget(u.cbAutoHideDownloadCompleted);
    box->addWidget(u.cbUseArchiveFile);

    box = group(general, QObject::tr("Look"));
    relabel(u.labelConfigureTheme, "Theme(Need A Restart)", QObject::tr("Theme"));
    relabel(u.labelConfigureLanguage, "Select Language", QObject::tr("Language"));
    relabel(u.cbShowTrayIcon, "Show Tray Icon", QObject::tr("Keep running in the system tray"));
    setting(box, u.labelConfigureTheme, QObject::tr("Restart the app to see it"), {u.comboBoxConfigureDarkTheme, u.pbOpenThemeFolder});
    setting(box, u.labelConfigureLanguage, QString(), {u.cbConfigureLanguage});
    box->addWidget(u.cbShowTrayIcon);

    box = group(general, QObject::tr("Notifications"));
    relabel(u.cbConfigureNotifyWhenDownloadComplete, "Notify When Download Completes", QObject::tr("Tell me when a download finishes"));
    relabel(u.cbConfigureNotifyWhenAllDownloadCompltes, "Notify When All Downloads Complete", QObject::tr("Tell me when everything is finished"));
    box->addWidget(u.cbConfigureNotifyWhenDownloadComplete);
    box->addWidget(u.cbConfigureNotifyWhenAllDownloadCompltes);

    box = group(general, QObject::tr("Startup and tools"));
    relabel(u.cbConfigureUseSystemEngine, "Use Extension From System If Available", QObject::tr("Use extensions already installed on this computer"));
    relabel(u.cbConfigureUseSystemSupportingEngine, "Use Deno From System If Available", QObject::tr("Use Deno already installed on this computer"));
    setting(box, u.labelActionsAtStartup, QString(), {u.comboBoxActionsWhenStarting});
    box->addWidget(u.cbConfigureUseSystemEngine);
    box->addWidget(u.cbConfigureUseSystemSupportingEngine);

    auto *engine = scrollPage(u.EngineDefaultOptions);
    box = group(engine, QObject::tr("Engine"));
    relabel(u.labelConfigureEngines, "Engine's Name", QObject::tr("Engine"));
    setting(box, u.labelConfigureEngines, QString(), {u.cbConfigureEngines});
    setting(box, u.labelConfigureTextEncoding, QString(), {u.lineEditConfigureTextEncoding, u.cbDenoEnableAutoDownload});
    setting(box, u.labelPathToCookieFile, QString(), {u.lineEditConfigureCookieBrowserName, u.pbConfigureSetPathToCookieFile, u.cbCookieSource});
    box = group(engine, QObject::tr("Default download options"));
    relabel(u.labelConfigureOptionsToAdd, "Options To Add", QObject::tr("New options"));
    relabel(u.pbConfigureEngineDefaultOptions, "Set Defaults", QObject::tr("Reset to defaults"));
    table(box, u.tableWidgetEnginesDefaultOptions);
    setting(box, u.labelConfigureOptionsToAdd, QString(), {u.lineEditAddDefaultDownloadOption});
    buttons(box, {u.pbConfigureEngineDefaultOptions, u.pbAddDefaultDownloadOption});

    box = group(scrollPage(u.tabPresetOptions), QObject::tr("Download presets"));
    relabel(u.labelConfugureUiName, "Ui Name", QObject::tr("Name"));
    relabel(u.pbConfigureSetPresetDefaults, "Set Defaults", QObject::tr("Reset to defaults"));
    table(box, u.tableWidgetConfigurePresetOptions);
    setting(box, u.labelConfugureWebSite, QString(), {u.lineEditConfigureWebsite});
    setting(box, u.labelConfugureUiName, QString(), {u.lineEditConfigureUiName});
    setting(box, u.labelConfigureOptionsPresetOptiions, QString(), {u.lineEditConfigurePresetOptions});
    buttons(box, {u.pbConfigureSetPresetDefaults, u.pbConfigureAddToPresetList});

    auto *extensions = scrollPage(u.tabWidgetConfigureExtensions);
    box = group(extensions, QObject::tr("Extensions"));
    box->addWidget(caption(QObject::tr("Extensions add support for more websites and tools."), box->parentWidget()));
    setRole(u.pbConfigureAddAPlugin, Role::Secondary, "plus");
    setRole(u.pbConfigureUpdateExtensions, Role::Secondary, "refresh-cw");
    setRole(u.pbConfigureRemoveAPlugin, Role::Danger, "trash-2");
    setRole(u.pbOpenBinFolder, Role::Secondary, "folder-open");
    setRole(u.pbOpenExtensionFolder, Role::Secondary, "folder-open");
    for (auto *it : {u.pbConfigureAddAPlugin, u.pbConfigureUpdateExtensions, u.pbConfigureRemoveAPlugin})
        box->addWidget(it);
    box = group(extensions, QObject::tr("Folders"));
    box->addWidget(u.pbOpenBinFolder);
    box->addWidget(u.pbOpenExtensionFolder);

    box = group(scrollPage(u.UrlManager), QObject::tr("Link rules"));
    u.label_3->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.label_3->setProperty("modern", "caption");
    u.label_3->setWordWrap(true);
    relabel(u.label_3, "Set What Url Should Be Managed By What Engine", QObject::tr("Choose which engine handles which links"));
    relabel(u.label_4, "Url Filter", QObject::tr("Link contains"));
    relabel(u.labelConfigureEngines_2, "Engine's Name", QObject::tr("Engine"));
    box->addWidget(u.label_3);
    table(box, u.tableWidgetConfigureUrl);
    setting(box, u.label_4, QString(), {u.lineEditConfigureManageUrl});
    setting(box, u.labelConfigureEngines_2, QString(), {u.cbConfigureEnginesUrlManager});
    setting(box, u.label_5, QString(), {u.lineEditConfigureManageOptions});
    buttons(box, {u.pbConfigureManageUrl});

    box = group(scrollPage(u.tabProxySettings), QObject::tr("Proxy"));
    box->addWidget(u.rbNoProxy);
    box->addWidget(u.rbUseSystemProxy);
    box->addWidget(u.rbGetFromEnv);
    box->addWidget(u.rbUseManualProxy);
    u.labelProxy->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelProxy->setProperty("modern", "caption");
    u.labelProxy->setWordWrap(true);
    box->addWidget(u.labelProxy);
    box->addWidget(u.lineEditCustormProxyAddress);

    box = group(scrollPage(u.tabUiScale), QObject::tr("Size of text and buttons"));
    for (auto *it : {u.labelUIScaleCurrentValue, u.labelUIScale})
        it->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelUIScale->setProperty("modern", "caption");
    relabel(u.labelUIScale, "A Restart Is Required After Every Change", QObject::tr("Restart the app after every change"));
    box->addWidget(u.labelUIScaleCurrentValue);
    box->addWidget(u.labelUIScale);
    buttons(box, {u.pbConfigureScaleReset, u.pbConfigureScaleDown, u.pbConfigureScaleUp});

    auto *edit = dialog(u.EngineDefaultOptions, u.labelEditConfigOptions);
    setRole(u.pbConfigureSaveEditOption, Role::Primary);
    edit->addWidget(u.textEditConfigureEditOption);
    buttons(edit, {u.pbConfigureSaveEditOptionCancel, u.pbConfigureSaveEditOption});

    auto *reset = dialog(u.tabPresetOptions, u.labelBaseConfirmResetPreset);
    setRole(u.pbConfigureConfirmResetYes, Role::Primary);
    u.labelBaseConfirmResetPresetText->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelBaseConfirmResetPresetText->setWordWrap(true);
    reset->addWidget(u.labelBaseConfirmResetPresetText);
    buttons(reset, {u.pbConfigureConfirmResetNo, u.pbConfigureConfirmResetYes});

    u.pbConfigureQuit->hide();
}

void modern::buildAboutPage(Ui::MainWindow &u)
{
    auto *box = pageLayout(u.tabAbout);
    auto *frame = card(u.tabAbout);
    auto *line = new QHBoxLayout;
    line->addStretch(1);
    line->addWidget(frame, 8);
    line->addStretch(1);
    box->addLayout(line, 1);
    auto *content = new QVBoxLayout(frame);
    u.textBrowser->setFrameShape(QFrame::NoFrame);
    content->addWidget(u.textBrowser);
}
