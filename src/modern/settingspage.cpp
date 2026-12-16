/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include "ui_mainwindow.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QIntValidator>
#include <QShortcut>
#include <QUrl>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QRadioButton>
#include <QScrollArea>
#include <QTabBar>
#include <QTimer>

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
        if (e == "General Options")
            return QObject::tr("General");
        if (e == "Engine's Options")
            return QObject::tr("Engines");
        if (e == "Preset Options")
            return QObject::tr("Presets");
        if (e == "Extensions")
            return QObject::tr("Extensions");
        if (e == "Url Manager")
            return QObject::tr("Link rules");
        if (e == "Proxy Settings")
            return QObject::tr("Proxy");
        if (e == "UI Scale")
            return QObject::tr("Size");
        return e;
    }
    QTabWidget *tabs;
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
}

void modern::buildSettingsPage(Ui::MainWindow &u)
{
    auto *outer = pageLayout(u.tabConfigure);
    auto *top = new QHBoxLayout;
    top->addWidget(heading(QObject::tr("Settings"), u.tabConfigure), 1);
    top->addWidget(u.pbConfigureSave);
    outer->addLayout(top);
    outer->addSpacing(4);

    auto *body = new QHBoxLayout;
    body->setSpacing(20);
    auto *tabs = u.tabWidgetConfigure;
    auto *nav = new SectionList(u.tabConfigure);
    auto styleNav = [nav]() {
        const auto &cur = tokens();
        nav->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: 0; }"
            "QListWidget::item { padding: 10px 12px; border-radius: 10px; color: %2; }"
            "QListWidget::item:hover { color: %1; }"
            "QListWidget::item:selected { background: transparent; color: %1; }")
            .arg(cur.text.name(), cur.muted.name()));
    };
    styleNav();
    onThemeChanged(nav, styleNav);
    new Watch(nav, {QEvent::LanguageChange}, [nav]() {
        nav->doItemsLayout();
        nav->viewport()->update();
    });
    nav->setFixedWidth(148);
    nav->setTextElideMode(Qt::ElideNone);
    nav->setWordWrap(true);
    nav->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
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
    QObject::connect(u.pbConfigureSave, &QPushButton::clicked, u.pbConfigureSave, []() {
        toast(QObject::tr("Settings saved"));
    });
    // Ctrl+S saves only while Settings is on screen
    auto *save = new QShortcut(QKeySequence::Save, u.tabConfigure);
    save->setContext(Qt::WindowShortcut);
    QObject::connect(save, &QShortcut::activated, u.pbConfigureSave, [&u]() {
        if (u.tabConfigure->isVisible() && u.pbConfigureSave->isEnabled() && !hasActiveOverlay(u.tabConfigure->window()))
            u.pbConfigureSave->click();
    });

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
    // Opens what the box says, also before it was saved
    auto *openPath = new QPushButton(QObject::tr("Open"), box->parentWidget());
    setRole(openPath, Role::Ghost);
    openPath->setToolTip(QObject::tr("Open this folder"));
    QObject::connect(openPath, &QPushButton::clicked, openPath, [&u]() {
        const auto path = u.lineEditConfigureDownloadPath->text().trimmed();
        if (!path.isEmpty() && QDir(path).exists())
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        else
            toast(QObject::tr("This folder does not exist yet"));
    });
    setting(box, u.labelConfigureDownloadPath, QString(), {u.lineEditConfigureDownloadPath, u.pbConfigureDownloadPath, openPath});
    u.lineEditConfigureMaximuConcurrentDownloads->setValidator(new QIntValidator(1, 32, u.lineEditConfigureMaximuConcurrentDownloads));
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
    setting(box, u.labelConfigureTheme, QObject::tr("Changes apply right away"), {u.comboBoxConfigureDarkTheme, u.pbOpenThemeFolder});
    setting(box, u.labelConfigureLanguage, QString(), {u.cbConfigureLanguage});
    auto *smooth = new QCheckBox(QObject::tr("Smooth animations"), box->parentWidget());
    smooth->setChecked(motionEnabled());
    QObject::connect(smooth, &QCheckBox::toggled, [](bool e) { toggleMotion(e); });
    box->addWidget(smooth);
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

    auto *edit = dialog(u.EngineDefaultOptions, u.labelEditConfigOptions, u.pbConfigureSaveEditOptionCancel);
    setRole(u.pbConfigureSaveEditOption, Role::Primary);
    setRole(u.pbConfigureSaveEditOptionCancel, Role::Secondary);
    edit->addWidget(u.textEditConfigureEditOption);
    buttons(edit, {u.pbConfigureSaveEditOptionCancel, u.pbConfigureSaveEditOption});

    auto *reset = dialog(u.tabPresetOptions, u.labelBaseConfirmResetPreset, u.pbConfigureConfirmResetNo);
    setRole(u.pbConfigureConfirmResetYes, Role::Primary);
    setRole(u.pbConfigureConfirmResetNo, Role::Secondary);
    u.labelBaseConfirmResetPresetText->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    u.labelBaseConfirmResetPresetText->setWordWrap(true);
    reset->addWidget(u.labelBaseConfirmResetPresetText);
    buttons(reset, {u.pbConfigureConfirmResetNo, u.pbConfigureConfirmResetYes});

    u.pbConfigureQuit->hide();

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
