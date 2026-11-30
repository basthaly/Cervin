// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: 2016 Citra Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <array>
#include <cstdlib>
#include <chrono>
#include <memory>
#include <QAbstractButton>
#include <QBoxLayout>
#include <QDialogButtonBox>
#include <QSignalBlocker>
#include <QGroupBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QStyle>
#include <QTextDocumentFragment>
#include <QCoreApplication>
#include <QDir>
#include <QScrollArea>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include "common/logging.h"
#include "common/settings.h"
#include "common/settings_enums.h"
#include "core/core.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/util/vk.h"
#include "ui_configure.h"
#include "yuzu/configuration/configure_applets.h"
#include "yuzu/configuration/configure_audio.h"
#include "yuzu/configuration/configure_cpu.h"
#include "yuzu/configuration/configure_debug_tab.h"
#include "yuzu/configuration/configure_dialog.h"
#include "yuzu/configuration/configure_filesystem.h"
#include "yuzu/configuration/configure_general.h"
#include "yuzu/configuration/configure_graphics.h"
#include "yuzu/configuration/configure_graphics_advanced.h"
#include "yuzu/configuration/configure_graphics_extensions.h"
#include "yuzu/configuration/configure_hotkeys.h"
#include "yuzu/configuration/configure_input.h"
#include "yuzu/configuration/configure_input_player.h"
#include "yuzu/configuration/configure_network.h"
#include "yuzu/configuration/configure_profile_manager.h"
#include "yuzu/configuration/configure_system.h"
#include "yuzu/configuration/configure_ui.h"
#include "yuzu/configuration/configure_web.h"
#include "yuzu/hotkeys.h"
#include "yuzu/fritchii/fritchii_ui.h"

namespace {
/// Cervin: how long each Settings tab takes to build (owner 2026-11-28: Settings open slowly).
template <typename Make>
auto TimedTab(const char* name, Make&& make) {
    const auto begin = std::chrono::steady_clock::now();
    auto tab = make();
    LOG_DEBUG(Frontend, "Settings: {} built in {} ms", name,
             std::chrono::duration_cast<std::chrono::milliseconds>(
                 std::chrono::steady_clock::now() - begin)
                 .count());
    return tab;
}
} // namespace

ConfigureDialog::ConfigureDialog(QWidget* parent, HotkeyRegistry& registry_,
                                 InputCommon::InputSubsystem* input_subsystem_,
                                 std::vector<VkDeviceInfo::Record>& vk_device_records_,
                                 Core::System& system_, bool enable_web_config_)
    : QDialog(parent), ui{std::make_unique<Ui::ConfigureDialog>()}, registry(registry_),
      system{system_},
      builder{std::make_unique<ConfigurationShared::Builder>(this, !system_.IsPoweredOn())},
      input_subsystem{input_subsystem_}, vk_device_records{vk_device_records_},
      enable_web_config{enable_web_config_} {
    Settings::SetConfiguringGlobal(true);
    const auto timing_begin = std::chrono::steady_clock::now();
    const auto since = [&timing_begin] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - timing_begin)
            .count();
    };

    ui->setupUi(this);

    // Cervin (owner 2026-11-28: Settings took 1.5 s to open): a tab is built when its group is
    // first shown, the others one by one once the page is up (BuildNextTab). Without the
    // Fritchii UI every tab is built here, as before.
    if (!FritchiiUi::Enabled()) {
        for (int id = 0; id < TabCount; ++id) {
            Tab(static_cast<TabId>(id));
        }
        ui->tabWidget->addTab(applets_tab.get(), tr("Applets"));
        ui->tabWidget->addTab(audio_tab.get(), tr("Audio"));
        ui->tabWidget->addTab(cpu_tab.get(), tr("CPU"));
        ui->tabWidget->addTab(debug_tab_tab.get(), tr("Debug"));
        ui->tabWidget->addTab(filesystem_tab.get(), tr("Filesystem"));
        ui->tabWidget->addTab(general_tab.get(), tr("General"));
        ui->tabWidget->addTab(graphics_tab.get(), tr("Graphics"));
        ui->tabWidget->addTab(graphics_advanced_tab.get(), tr("GraphicsAdvanced"));
        ui->tabWidget->addTab(graphics_extensions_tab.get(), tr("GraphicsExtra"));
        ui->tabWidget->addTab(hotkeys_tab.get(), tr("Hotkeys"));
        ui->tabWidget->addTab(input_tab.get(), tr("Controls"));
        ui->tabWidget->addTab(profile_tab.get(), tr("Profiles"));
        ui->tabWidget->addTab(network_tab.get(), tr("Network"));
        ui->tabWidget->addTab(system_tab.get(), tr("System"));
        ui->tabWidget->addTab(ui_tab.get(), tr("Game List"));
        ui->tabWidget->addTab(web_tab.get(), tr("Web"));
    }

    SetConfiguration();
    // The list's rows take their height from the style sheet (padding): polished first, or they
    // pile up on each other (they were sized before the style applied).
    ensurePolished();
    ui->selectorList->ensurePolished();
    PopulateSelectionList();

    connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this](int index) {
        if (index != -1 && debug_tab_tab) {
            debug_tab_tab->SetCurrentIndex(0);
        }
    });
    connect(ui->selectorList, &QListWidget::itemSelectionChanged, this,
            &ConfigureDialog::UpdateVisibleTabs);

    if (system.IsPoweredOn()) {
        QPushButton* apply_button = ui->buttonBox->addButton(QDialogButtonBox::Apply);
        connect(apply_button, &QAbstractButton::clicked, this,
                &ConfigureDialog::HandleApplyButtonClicked);
    }

    if (!FritchiiUi::Enabled()) {
        adjustSize(); // the Fritchii page takes the main window's size instead
    }
    ui->selectorList->setCurrentRow(0);
    LOG_INFO(Frontend, "Settings: first group shown at {} ms", since());
    if (FritchiiUi::Enabled()) {
        // After the first group is shown: its pages sit in scroll areas by then, so the window
        // can take a normal size.
        setWindowTitle(tr("Settings"));
        ui->label->setText(tr("Some settings can't change while a game runs."));
        ui->label->setVisible(system.IsPoweredOn());
        BuildCervinShell();
        layout()->setSizeConstraint(QLayout::SetNoConstraint);
        setMinimumSize(640, 460);
        // Cervin: Settings open over the whole main window, at its size (maximized with it), not
        // as a small window in its middle (owner 2026-11-24: the cards need the room).
        resize(1080, 700);
        QTimer::singleShot(0, this, [this] {
            if (!isWindow()) {
                return; // a page of the main window (FritchiiUi::EmbedInMainWindow)
            }
            QWidget* const owner = parentWidget() != nullptr ? parentWidget()->window() : nullptr;
            if (owner != nullptr && owner->isMaximized()) {
                setWindowState(windowState() | Qt::WindowMaximized);
                return;
            }
            QScreen* const screen = owner != nullptr && owner->screen() != nullptr ? owner->screen()
                                                                                 : this->screen();
            if (screen == nullptr) {
                return;
            }
            const QRect area = screen->availableGeometry();
            QRect target = owner != nullptr ? owner->geometry() : area;
            target = target.intersected(area);
            if (target.width() < 640 || target.height() < 460) {
                target = QRect(area.topLeft(), QSize(area.width() * 9 / 10, area.height() * 88 / 100));
                target.moveCenter(area.center());
            }
            setGeometry(target);
        });

        // OoT's own values (Configure Game) beat these, the usual "my settings didn't apply".
        if (const QStringList overrides = FritchiiUi::OcarinaGameOverrides();
            !overrides.isEmpty()) {
            auto* const banner = new QWidget(this);
            auto* const row = new QHBoxLayout(banner);
            row->setContentsMargins(0, 0, 0, 8);
            auto* const text = new QLabel(
                tr("Ocarina of Time keeps its own value for %n of these settings, so changes "
                   "here don't reach it.",
                   nullptr, static_cast<int>(overrides.size())),
                banner);
            text->setWordWrap(true);
            text->setToolTip(overrides.join(QLatin1Char('\n')));
            auto* const use_global = new QPushButton(tr("Use these for OoT too"), banner);
            row->addWidget(text, 1);
            row->addWidget(use_global);
            if (auto* const main = qobject_cast<QBoxLayout*>(layout())) {
                main->insertWidget(0, banner);
            }
            connect(use_global, &QPushButton::clicked, this, [banner] {
                if (FritchiiUi::ClearOcarinaGameOverrides()) {
                    banner->hide();
                }
            });
        }
    }

    // Selects the leftmost button on the bottom bar (Cancel as of writing)
    ui->buttonBox->setFocus();
    if (FritchiiUi::Enabled()) {
        QTimer::singleShot(250, this, &ConfigureDialog::BuildNextTab);
        // Once the page sits in the main window (its style may change there): rows sized again.
        QTimer::singleShot(0, this, [this] { ui->selectorList->doItemsLayout(); });
    }
}

void ConfigureDialog::ShowControls(int player) {
    for (int row = 0; row < ui->selectorList->count(); ++row) {
        const int group = ui->selectorList->item(row)->data(Qt::UserRole).toInt();
        if (group < 0 || group >= static_cast<int>(groups.size())) {
            continue;
        }
        const auto& ids = groups[static_cast<size_t>(group)];
        if (std::find(ids.begin(), ids.end(), TabId::Input) != ids.end()) {
            ui->selectorList->setCurrentRow(row);
            // The page fills its tabs when shown: the player once it has.
            QTimer::singleShot(0, this, [this, player] {
                if (player >= 0 && player < ui->tabWidget->count()) {
                    ui->tabWidget->setCurrentIndex(player);
                }
            });
            return;
        }
    }
}

void ConfigureDialog::SaveScreenshots(const QString& folder) {
    QDir().mkpath(folder);
    grab().save(folder + QStringLiteral("/dialog.png"));
    // CERVIN_TEST_SETTINGS_ROW=<n>: the whole dialog on that group (row.png).
    if (const char* row = std::getenv("CERVIN_TEST_SETTINGS_ROW"); row != nullptr && row[0] != 0) {
        ui->selectorList->setCurrentRow(std::atoi(row));
        QCoreApplication::processEvents();
        grab().save(folder + QStringLiteral("/row.png"));
        ui->selectorList->setCurrentRow(0);
        QCoreApplication::processEvents();
    }
    // CERVIN_TEST_SETTINGS_PRESET=<0..2>: the Graphics group (video.png), then that preset
    // applied (video-preset.png).
    if (const char* preset = std::getenv("CERVIN_TEST_SETTINGS_PRESET");
        preset != nullptr && preset[0] != 0 && preset_bar != nullptr) {
        ui->selectorList->setCurrentRow(1);
        QCoreApplication::processEvents();
        grab().save(folder + QStringLiteral("/video.png"));
        ApplyPreset(std::atoi(preset));
        QCoreApplication::processEvents();
        grab().save(folder + QStringLiteral("/video-preset.png"));
        ui->selectorList->setCurrentRow(0);
        QCoreApplication::processEvents();
    }
    // CERVIN_TEST_SETTINGS_SEARCH=<words>: the search's results too (search.png).
    if (const char* words = std::getenv("CERVIN_TEST_SETTINGS_SEARCH");
        words != nullptr && words[0] != 0 && search_box != nullptr) {
        search_box->setText(QString::fromLocal8Bit(words));
        RunSearch();
        QCoreApplication::processEvents();
        grab().save(folder + QStringLiteral("/search.png"));
        search_box->clear();
    }
    for (int row = 0; row < ui->selectorList->count(); ++row) {
        ui->selectorList->setCurrentRow(row);
        QCoreApplication::processEvents();
        for (int index = 0; index < ui->tabWidget->count(); ++index) {
            ui->tabWidget->setCurrentIndex(index);
            QCoreApplication::processEvents();
            QWidget* page = ui->tabWidget->widget(index);
            if (auto* const area = qobject_cast<QScrollArea*>(page); area && area->widget()) {
                page = area->widget();
            }
            page->grab().save(
                QStringLiteral("%1/%2-%3.png").arg(folder).arg(row).arg(index));
        }
    }
    ui->selectorList->setCurrentRow(0);
}

QWidget* ConfigureDialog::Tab(TabId id) {
    const auto make = [this](auto& tab, const char* name, auto&& create) -> QWidget* {
        if (!tab) {
            Settings::SetConfiguringGlobal(true);
            tab = TimedTab(name, create);
        }
        return tab.get();
    };
    Core::System& system_ = system;
    switch (id) {
    case TabId::Applets:
        return make(applets_tab, "applets", [&] {
            return std::make_unique<ConfigureApplets>(system_, nullptr, *builder, this);
        });
    case TabId::Audio:
        return make(audio_tab, "audio", [&] {
            return std::make_unique<ConfigureAudio>(system_, nullptr, *builder, this);
        });
    case TabId::Cpu:
        return make(cpu_tab, "cpu", [&] {
            return std::make_unique<ConfigureCpu>(system_, nullptr, *builder, this);
        });
    case TabId::Debug:
        return make(debug_tab_tab, "debug",
                    [&] { return std::make_unique<ConfigureDebugTab>(system_, this); });
    case TabId::Filesystem:
        return make(filesystem_tab, "filesystem",
                    [&] { return std::make_unique<ConfigureFilesystem>(this); });
    case TabId::General:
        return make(general_tab, "general", [&] {
            auto tab = std::make_unique<ConfigureGeneral>(system_, nullptr, *builder, this);
            tab->SetResetCallback([this] { this->close(); });
            connect(tab.get(), &ConfigureGeneral::ExternalContentDirsChanged, this,
                    &ConfigureDialog::ExternalContentDirsChanged);
            return tab;
        });
    case TabId::GraphicsAdvanced:
        return make(graphics_advanced_tab, "graphics advanced", [&] {
            return std::make_unique<ConfigureGraphicsAdvanced>(system_, nullptr, *builder, this);
        });
    case TabId::GraphicsExtensions:
        return make(graphics_extensions_tab, "graphics extensions", [&] {
            return std::make_unique<ConfigureGraphicsExtensions>(system_, nullptr, *builder,
                                                                 this);
        });
    case TabId::Ui:
        return make(ui_tab, "interface", [&] {
            auto tab = std::make_unique<ConfigureUi>(system_, this);
            connect(tab.get(), &ConfigureUi::LanguageChanged, this,
                    &ConfigureDialog::OnLanguageChanged);
            if (FritchiiUi::Enabled()) {
                tab->setAccessibleName(tr("Interface"));
            }
            return tab;
        });
    case TabId::Graphics:
        // It tells these two about its changes, so they come first.
        Tab(TabId::GraphicsAdvanced);
        Tab(TabId::Ui);
        return make(graphics_tab, "graphics", [&] {
            return std::make_unique<ConfigureGraphics>(
                system_, vk_device_records,
                [this]() {
                    if (graphics_advanced_tab) {
                        graphics_advanced_tab->ExposeComputeOption();
                    }
                },
                [this](Settings::AspectRatio ratio, Settings::ResolutionSetup setup) {
                    if (ui_tab) {
                        ui_tab->UpdateScreenshotInfo(ratio, setup);
                    }
                },
                nullptr, *builder, this);
        });
    case TabId::Hotkeys:
        return make(hotkeys_tab, "hotkeys", [&] {
            auto tab = std::make_unique<ConfigureHotkeys>(system_.HIDCore(), this);
            tab->Populate(registry);
            if (FritchiiUi::Enabled()) {
                tab->setAccessibleName(tr("Shortcuts"));
            }
            return tab;
        });
    case TabId::Input:
        return make(input_tab, "controls", [&] {
            auto tab = std::make_unique<ConfigureInput>(system_, this);
            tab->Initialize(input_subsystem);
            return tab;
        });
    case TabId::Network:
        return make(network_tab, "network",
                    [&] { return std::make_unique<ConfigureNetwork>(system_, this); });
    case TabId::Profile:
        return make(profile_tab, "users", [&] {
            auto tab = std::make_unique<ConfigureProfileManager>(system_, this);
            if (FritchiiUi::Enabled()) {
                tab->setAccessibleName(tr("Users"));
            }
            return tab;
        });
    case TabId::System:
        return make(system_tab, "system", [&] {
            return std::make_unique<ConfigureSystem>(system_, nullptr, *builder, this);
        });
    case TabId::Web:
        return make(web_tab, "web", [&] {
            auto tab = std::make_unique<ConfigureWeb>(this);
            tab->SetWebServiceConfigEnabled(enable_web_config);
            return tab;
        });
    case TabId::TabCount:
        break;
    }
    return nullptr;
}

QList<QWidget*> ConfigureDialog::GroupTabs(int group) {
    QList<QWidget*> tabs;
    if (group < 0 || static_cast<size_t>(group) >= groups.size()) {
        return tabs;
    }
    for (const TabId id : groups[group]) {
        QWidget* const tab = Tab(id);
        if (id == TabId::Input) {
            tabs.append(input_tab->GetSubTabs());
        } else if (tab != nullptr) {
            tabs.append(tab);
        }
    }
    return tabs;
}

void ConfigureDialog::BuildNextTab() {
    // One tab per turn of the event loop, in the order of the list, so the page stays usable.
    for (const auto& group : groups) {
        for (const TabId id : group) {
            if (!IsBuilt(id)) {
                Tab(id);
                QTimer::singleShot(0, this, &ConfigureDialog::BuildNextTab);
                return;
            }
        }
    }
    LOG_INFO(Frontend, "Settings: every tab built");
}

bool ConfigureDialog::IsBuilt(TabId id) const {
    switch (id) {
    case TabId::Applets:
        return applets_tab != nullptr;
    case TabId::Audio:
        return audio_tab != nullptr;
    case TabId::Cpu:
        return cpu_tab != nullptr;
    case TabId::Debug:
        return debug_tab_tab != nullptr;
    case TabId::Filesystem:
        return filesystem_tab != nullptr;
    case TabId::General:
        return general_tab != nullptr;
    case TabId::GraphicsAdvanced:
        return graphics_advanced_tab != nullptr;
    case TabId::GraphicsExtensions:
        return graphics_extensions_tab != nullptr;
    case TabId::Ui:
        return ui_tab != nullptr;
    case TabId::Graphics:
        return graphics_tab != nullptr;
    case TabId::Hotkeys:
        return hotkeys_tab != nullptr;
    case TabId::Input:
        return input_tab != nullptr;
    case TabId::Network:
        return network_tab != nullptr;
    case TabId::Profile:
        return profile_tab != nullptr;
    case TabId::System:
        return system_tab != nullptr;
    case TabId::Web:
        return web_tab != nullptr;
    case TabId::TabCount:
        break;
    }
    return true;
}

ConfigureDialog::~ConfigureDialog() = default;

void ConfigureDialog::SetConfiguration() {}

void ConfigureDialog::ApplyConfiguration() {
    // A tab never built was never shown: its settings are untouched.
    if (general_tab) {
        general_tab->ApplyConfiguration();
    }
    if (ui_tab) {
        ui_tab->ApplyConfiguration();
    }
    if (system_tab) {
        system_tab->ApplyConfiguration();
    }
    if (profile_tab) {
        profile_tab->ApplyConfiguration();
    }
    if (filesystem_tab) {
        filesystem_tab->ApplyConfiguration();
    }
    if (input_tab) {
        input_tab->ApplyConfiguration();
    }
    if (hotkeys_tab) {
        hotkeys_tab->ApplyConfiguration(registry);
    }
    if (cpu_tab) {
        cpu_tab->ApplyConfiguration();
    }
    if (graphics_tab) {
        graphics_tab->ApplyConfiguration();
    }
    if (graphics_advanced_tab) {
        graphics_advanced_tab->ApplyConfiguration();
    }
    if (graphics_extensions_tab) {
        graphics_extensions_tab->ApplyConfiguration();
    }
    if (audio_tab) {
        audio_tab->ApplyConfiguration();
    }
    if (debug_tab_tab) {
        debug_tab_tab->ApplyConfiguration();
    }
    if (web_tab) {
        web_tab->ApplyConfiguration();
    }
    if (network_tab) {
        network_tab->ApplyConfiguration();
    }
    if (applets_tab) {
        applets_tab->ApplyConfiguration();
    }
    system.ApplySettings();
    Settings::LogSettings();
}

void ConfigureDialog::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        RetranslateUI();
    }

    QDialog::changeEvent(event);
}

void ConfigureDialog::RetranslateUI() {
    const int old_row = ui->selectorList->currentRow();
    const int old_index = ui->tabWidget->currentIndex();

    ui->retranslateUi(this);

    PopulateSelectionList();
    ui->selectorList->setCurrentRow(old_row);

    UpdateVisibleTabs();
    ui->tabWidget->setCurrentIndex(old_index);
}

void ConfigureDialog::HandleApplyButtonClicked() {
    UISettings::values.configuration_applied = true;
    ApplyConfiguration();
}

void ConfigureDialog::PopulateSelectionList() {
    using enum TabId;
    std::vector<std::pair<QString, std::vector<TabId>>> items;
    if (FritchiiUi::Enabled()) {
        // Fritchii: everyday settings first, everything a player rarely needs under Advanced.
        items = {{tr("General"), {General, Ui, Hotkeys}},
                 {tr("Graphics"), {Graphics, GraphicsAdvanced, GraphicsExtensions}},
                 {tr("Controls"), {Input}},
                 {tr("Audio"), {Audio}},
                 {tr("System"), {System, Profile}},
                 {tr("Advanced"), {Cpu, Network, Filesystem, Applets, Web, Debug}}};
    } else {
        items = {{tr("General"), {General, Hotkeys, Ui, Web, Debug}},
                 {tr("System"), {System, Profile, Network, Filesystem, Applets}},
                 {tr("CPU"), {Cpu}},
                 {tr("Graphics"), {Graphics, GraphicsAdvanced, GraphicsExtensions}},
                 {tr("Audio"), {Audio}},
                 {tr("Controls"), {Input}}};
    }

    [[maybe_unused]] const QSignalBlocker blocker(ui->selectorList);

    ui->selectorList->clear();
    groups.clear();
    for (auto& entry : items) {
        auto* const item = new QListWidgetItem(entry.first);
        item->setData(Qt::UserRole, static_cast<int>(groups.size()));
        groups.push_back(std::move(entry.second));
        ui->selectorList->addItem(item);
    }
}

void ConfigureDialog::OnLanguageChanged(const QString& locale) {
    emit LanguageChanged(locale);
    //  Reloading the game list is needed to force retranslation.
    UISettings::values.is_game_list_reload_pending = true;
    // first apply the configuration, and then restore the display
    ApplyConfiguration();
    RetranslateUI();
    SetConfiguration();
}

void ConfigureDialog::UpdateVisibleTabs() {
    const auto items = ui->selectorList->selectedItems();
    if (items.isEmpty()) {
        return;
    }

    [[maybe_unused]] const QSignalBlocker blocker(ui->tabWidget);

    ui->tabWidget->clear();

    const auto tabs = GroupTabs(items[0]->data(Qt::UserRole).toInt());

    for (auto* const tab : tabs) {
        LOG_DEBUG(Frontend, "{}", tab->accessibleName().toStdString());
        ui->tabWidget->addTab(FritchiiUi::SettingsPage(tab), tab->accessibleName());
    }
}

void ConfigureDialog::BuildCervinShell() {
    // The sidebar: the title, the search, the groups.
    auto* sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("CervinSettingsSidebar"));
    sidebar->setFixedWidth(250);
    auto* side = new QVBoxLayout(sidebar);
    side->setContentsMargins(4, 6, 12, 6);
    side->setSpacing(12);
    auto* title = new QLabel(tr("Settings"), sidebar);
    title->setObjectName(QStringLiteral("CervinSettingsTitle"));
    side->addWidget(title);
    search_box = new QLineEdit(sidebar);
    search_box->setObjectName(QStringLiteral("CervinSettingsSearch"));
    search_box->setPlaceholderText(tr("Search a setting"));
    search_box->setClearButtonEnabled(true);
    search_box->setFocusPolicy(Qt::ClickFocus);
    search_box->addAction(FritchiiUi::Icon(QStringLiteral("search"), 16),
                          QLineEdit::LeadingPosition);
    side->addWidget(search_box);
    const int at = ui->horizontalLayout->indexOf(ui->selectorList);
    ui->horizontalLayout->removeWidget(ui->selectorList);
    ui->selectorList->setParent(sidebar);
    ui->selectorList->setMinimumWidth(0);
    ui->selectorList->setMaximumWidth(QWIDGETSIZE_MAX);
    side->addWidget(ui->selectorList, 1);
    search_results = new QListWidget(sidebar);
    search_results->setObjectName(QStringLiteral("CervinSettingsResults"));
    search_results->setWordWrap(true);
    search_results->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    search_results->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    search_results->hide();
    side->addWidget(search_results, 1);
    ui->horizontalLayout->insertWidget(std::max(0, at), sidebar);

    // The group's name over its pages.
    auto* content = new QWidget(this);
    auto* column = new QVBoxLayout(content);
    content_column = column;
    column->setContentsMargins(12, 0, 0, 0);
    column->setSpacing(6);
    page_heading = new QLabel(content);
    page_heading->setObjectName(QStringLiteral("CervinSettingsHeading"));
    column->addWidget(page_heading);

    // The Graphics group's presets, over its pages.
    preset_bar = new QWidget(content);
    auto* preset_column = new QVBoxLayout(preset_bar);
    preset_column->setContentsMargins(4, 0, 4, 8);
    preset_column->setSpacing(8);
    auto* preset_row = new QHBoxLayout;
    preset_row->setSpacing(12);
    const std::array<std::pair<QString, QString>, 4> presets{{
        {tr("Quality"), tr("The best picture, for big cards.")},
        {tr("Balanced"), tr("Like the console, smooth and sharp.")},
        {tr("Performance"), tr("Frame rate first.")},
        {tr("Custom"), tr("Your own settings, below.")},
    }};
    for (size_t i = 0; i < presets.size(); ++i) {
        auto* card = new QPushButton(preset_bar);
        card->setObjectName(QStringLiteral("CervinPresetCard"));
        card->setCursor(i < 3 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        card->setMinimumHeight(92);
        auto* card_layout = new QVBoxLayout(card);
        card_layout->setContentsMargins(16, 12, 16, 12);
        card_layout->setSpacing(4);
        auto* name = new QLabel(presets[i].first, card);
        name->setObjectName(QStringLiteral("CervinPresetName"));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto* text = new QLabel(presets[i].second, card);
        text->setObjectName(QStringLiteral("CervinPresetText"));
        text->setWordWrap(true);
        text->setAttribute(Qt::WA_TransparentForMouseEvents);
        card_layout->addWidget(name);
        card_layout->addWidget(text);
        if (i < 3) {
            connect(card, &QPushButton::clicked, this,
                    [this, i] { ApplyPreset(static_cast<int>(i)); });
        }
        preset_row->addWidget(card, 1);
        preset_cards.push_back(card);
    }
    preset_column->addLayout(preset_row);
    preset_note = new QLabel(preset_bar);
    preset_note->setObjectName(QStringLiteral("CervinPresetNote"));
    preset_note->setWordWrap(true);
    preset_column->addWidget(preset_note);
    column->addWidget(preset_bar);
    const int tabs_at = ui->horizontalLayout->indexOf(ui->tabWidget);
    ui->horizontalLayout->removeWidget(ui->tabWidget);
    ui->tabWidget->setParent(content);
    column->addWidget(ui->tabWidget, 1);
    ui->horizontalLayout->insertWidget(std::max(0, tabs_at), content, 1);
    ui->horizontalLayout->setSpacing(16);
    layout()->setContentsMargins(24, 20, 28, 18);
    const auto heading = [this] {
        const auto items = ui->selectorList->selectedItems();
        page_heading->setText(items.isEmpty() ? QString{} : items[0]->text());
    };
    connect(ui->selectorList, &QListWidget::itemSelectionChanged, this, heading);
    connect(ui->selectorList, &QListWidget::itemSelectionChanged, this,
            &ConfigureDialog::UpdatePresetBar);
    connect(ui->buttonBox, &QDialogButtonBox::clicked, this,
            [this] { QTimer::singleShot(0, this, &ConfigureDialog::UpdatePresetBar); });
    heading();
    UpdatePresetBar();

    search_timer = new QTimer(this);
    search_timer->setSingleShot(true);
    search_timer->setInterval(250);
    connect(search_timer, &QTimer::timeout, this, &ConfigureDialog::RunSearch);
    connect(search_box, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (text.trimmed().isEmpty()) {
            search_timer->stop();
            search_results->hide();
            ui->selectorList->show();
            return;
        }
        search_timer->start();
    });
    connect(search_results, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!(item->flags() & Qt::ItemIsEnabled)) {
            return;
        }
        const int group = item->data(Qt::UserRole).toInt();
        const int tab = item->data(Qt::UserRole + 1).toInt();
        QPointer<QWidget> target =
            qobject_cast<QWidget*>(item->data(Qt::UserRole + 2).value<QObject*>());
        for (int row = 0; row < ui->selectorList->count(); ++row) {
            if (ui->selectorList->item(row)->data(Qt::UserRole).toInt() == group) {
                ui->selectorList->setCurrentRow(row);
                break;
            }
        }
        ui->tabWidget->setCurrentIndex(tab);
        if (target.isNull()) {
            return;
        }
        // Scroll to it and light it up for a moment.
        QTimer::singleShot(0, this, [target] {
            if (target.isNull()) {
                return;
            }
            for (QWidget* parent = target->parentWidget(); parent != nullptr;
                 parent = parent->parentWidget()) {
                if (auto* const area = qobject_cast<QScrollArea*>(parent)) {
                    area->ensureWidgetVisible(target, 0, 120);
                    break;
                }
            }
            target->setProperty("cervinFound", true);
            target->style()->unpolish(target);
            target->style()->polish(target);
            QTimer::singleShot(2500, target, [target] {
                if (target.isNull()) {
                    return;
                }
                target->setProperty("cervinFound", false);
                target->style()->unpolish(target);
                target->style()->polish(target);
            });
        });
    });
}

void ConfigureDialog::RunSearch() {
    const QStringList words =
        search_box->text().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return;
    }
    search_results->clear();
    const auto matches = [&words](const QString& text) {
        for (const QString& word : words) {
            if (!text.contains(word, Qt::CaseInsensitive)) {
                return false;
            }
        }
        return true;
    };
    int found = 0;
    for (int row = 0; row < ui->selectorList->count() && found < 80; ++row) {
        const int group = ui->selectorList->item(row)->data(Qt::UserRole).toInt();
        const QString group_name = ui->selectorList->item(row)->text();
        const QList<QWidget*> tabs = GroupTabs(group); // builds the pages not built yet
        for (int index = 0; index < tabs.size() && found < 80; ++index) {
            QWidget* const tab = tabs[index];
            QStringList seen;
            for (QWidget* const widget : tab->findChildren<QWidget*>()) {
                QString text;
                if (auto* const label = qobject_cast<QLabel*>(widget)) {
                    text = QTextDocumentFragment::fromHtml(label->text()).toPlainText();
                } else if (auto* const button = qobject_cast<QAbstractButton*>(widget)) {
                    text = button->text();
                } else if (auto* const box = qobject_cast<QGroupBox*>(widget)) {
                    text = box->title();
                }
                text = text.simplified().remove(QLatin1Char('&'));
                if (text.size() < 3 || !matches(text) || seen.contains(text)) {
                    continue;
                }
                seen.append(text);
                const QString snippet =
                    text.size() > 90 ? text.left(88) + QStringLiteral("…") : text;
                auto* item = new QListWidgetItem(QStringLiteral("%1\n%2 › %3")
                                                     .arg(snippet, group_name,
                                                          tab->accessibleName()),
                                                 search_results);
                item->setToolTip(text);
                item->setData(Qt::UserRole, group);
                item->setData(Qt::UserRole + 1, index);
                item->setData(Qt::UserRole + 2, QVariant::fromValue<QObject*>(widget));
                if (++found >= 80) {
                    break;
                }
            }
        }
    }
    if (found == 0) {
        auto* item = new QListWidgetItem(tr("No setting matches."), search_results);
        item->setFlags(Qt::NoItemFlags);
    }
    ui->selectorList->hide();
    search_results->show();
}

namespace {

struct GraphicsPreset {
    Settings::ResolutionSetup resolution;
    Settings::NvidiaDlssQuality dlss;
    Settings::AntiAliasing anti_aliasing;
};

// The owner's values (2026-11-29): Quality, Balanced, Performance.
constexpr std::array<GraphicsPreset, 3> GraphicsPresets{{
    {Settings::ResolutionSetup::Res2X, Settings::NvidiaDlssQuality::Quality,
     Settings::AntiAliasing::Smaa},
    {Settings::ResolutionSetup::Res1X, Settings::NvidiaDlssQuality::Balanced,
     Settings::AntiAliasing::Fxaa},
    {Settings::ResolutionSetup::Res1X, Settings::NvidiaDlssQuality::Performance,
     Settings::AntiAliasing::None},
}};

} // namespace

void ConfigureDialog::UpdatePresetBar() {
    if (preset_bar == nullptr) {
        return;
    }
    bool graphics = false;
    if (const auto items = ui->selectorList->selectedItems(); !items.isEmpty()) {
        const int group = items[0]->data(Qt::UserRole).toInt();
        if (group >= 0 && group < static_cast<int>(groups.size())) {
            const auto& ids = groups[static_cast<size_t>(group)];
            graphics = std::find(ids.begin(), ids.end(), TabId::Graphics) != ids.end();
        }
    }
    preset_bar->setVisible(graphics);
    // The Controls group: the player cards over the player pages.
    bool controls = false;
    if (const auto items = ui->selectorList->selectedItems(); !items.isEmpty()) {
        const int group = items[0]->data(Qt::UserRole).toInt();
        if (group >= 0 && group < static_cast<int>(groups.size())) {
            const auto& ids = groups[static_cast<size_t>(group)];
            controls = std::find(ids.begin(), ids.end(), TabId::Input) != ids.end();
        }
    }
    if (QWidget* const cards = input_tab ? input_tab->PlayerCards() : nullptr) {
        if (!player_cards_placed && content_column != nullptr) {
            content_column->insertWidget(content_column->indexOf(preset_bar) + 1, cards);
            connect(input_tab.get(), &ConfigureInput::PlayerCardClicked, this,
                    [this](int index) { ui->tabWidget->setCurrentIndex(index); });
            connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this](int index) {
                if (input_tab && input_tab->PlayerCards() != nullptr &&
                    input_tab->PlayerCards()->isVisible()) {
                    input_tab->SetShownPlayer(index);
                }
            });
            player_cards_placed = true;
        }
        cards->setVisible(controls);
        if (controls) {
            input_tab->SetShownPlayer(ui->tabWidget->currentIndex());
        }
    }
    // The saved values (Apply or a preset): the one that matches, else Custom.
    int active = 3;
    for (size_t i = 0; i < GraphicsPresets.size(); ++i) {
        const auto& preset = GraphicsPresets[i];
        if (Settings::values.resolution_setup.GetValue(true) == preset.resolution &&
            Settings::values.nvidia_dlss_quality.GetValue(true) == preset.dlss &&
            Settings::values.anti_aliasing.GetValue(true) == preset.anti_aliasing) {
            active = static_cast<int>(i);
            break;
        }
    }
    const bool running = system.IsPoweredOn();
    for (size_t i = 0; i < preset_cards.size(); ++i) {
        QPushButton* const card = preset_cards[i];
        card->setProperty("cervinActive", static_cast<int>(i) == active);
        card->setEnabled(i == 3 || !running);
        card->setProperty("cervinLocked", i != 3 && running);
        card->style()->unpolish(card);
        card->style()->polish(card);
        for (QLabel* const label : card->findChildren<QLabel*>()) {
            label->style()->unpolish(label);
            label->style()->polish(label);
        }
    }
    preset_note->setText(running ? tr("Close the game to change the preset.")
                                 : tr("A preset sets the resolution, the DLSS priority and the "
                                      "anti-aliasing at once, right away. A game's own settings "
                                      "still come first."));
}

void ConfigureDialog::ApplyPreset(int preset) {
    if (preset < 0 || preset >= static_cast<int>(GraphicsPresets.size()) || system.IsPoweredOn()) {
        return;
    }
    // What the pages hold first (as Apply), then the preset, then the Graphics page again from
    // the values: its widgets would write their old choices back on OK.
    UISettings::values.configuration_applied = true;
    ApplyConfiguration();
    Settings::SetConfiguringGlobal(true);
    const auto& values = GraphicsPresets[static_cast<size_t>(preset)];
    Settings::values.resolution_setup.SetValue(values.resolution);
    Settings::values.nvidia_dlss_quality.SetValue(values.dlss);
    Settings::values.anti_aliasing.SetValue(values.anti_aliasing);
    LOG_INFO(Frontend, "Settings: graphics preset {} applied", preset);

    const int tab_index = ui->tabWidget->currentIndex();
    if (graphics_tab) {
        QObject* const wrapper = graphics_tab->property("FritchiiScroll").value<QObject*>();
        {
            [[maybe_unused]] const QSignalBlocker blocker(ui->tabWidget);
            ui->tabWidget->clear();
        }
        graphics_tab.reset();
        if (wrapper != nullptr) {
            wrapper->deleteLater();
        }
    }
    UpdateVisibleTabs();
    ui->tabWidget->setCurrentIndex(std::max(0, tab_index));
    UpdatePresetBar();
}
