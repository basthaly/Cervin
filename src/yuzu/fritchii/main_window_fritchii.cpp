// SPDX-License-Identifier: GPL-3.0-or-later

// MainWindow's Fritchii setup, kept out of main_window.cpp so merges stay clean. It runs
// once at the end of the constructor and does nothing in a build without the Fritchii look.

#include <cstdlib>
#include <functional>
#include <memory>

#include <QApplication>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QStatusBar>
#include <array>
#include <QDialog>
#include <QTimer>
#include <QUrl>

#include <fmt/format.h>
#include "common/game_presets.h"
#include "common/settings.h"
#include "common/param_package.h"
#include "core/core.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "qt_common/config/qt_config.h"
#include "qt_common/qt_common.h"
#include "qt_common/util/game.h"
#include "ui_main.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/bootmanager.h"
#include "yuzu/debugger/controller.h"
#include "yuzu/fritchii/controller_page.h"
#include "yuzu/fritchii/game_controls.h"
#include "yuzu/fritchii/quick_controller.h"
#include "yuzu/fritchii/quick_home.h"
#include "yuzu/fritchii/quick_rail.h"
#include "yuzu/fritchii/quick_room.h"
#include <QQuickItem>
#include <QQuickWidget>
#include <tuple>
#include "yuzu/fritchii/quick_menu.h"
#include "yuzu/fritchii/quick_popup.h"
#include "yuzu/fritchii/quick_status.h"
#include "yuzu/fritchii/quick_settings_page.h"
#include "yuzu/loading_screen.h"
#include "video_core/rasterizer_interface.h"
#include <QLabel>
#include "yuzu/fritchii/home.h"
#include "yuzu/fritchii/precompile_gate.h"
#include "yuzu/fritchii/nvidia_cache.h"
#include "yuzu/fritchii/whats_new.h"
#include "yuzu/game/game_list.h"
#include "yuzu/main_window.h"
#include "yuzu/multiplayer/state.h"
#include "yuzu/util/clickable_label.h"

void MainWindow::SetUpFritchiiUi() {
    if (!FritchiiUi::Enabled()) {
        return;
    }

    // For players whose cache went bad: the game's whole shader folder (pipeline caches,
    // precompiled pipelines and what their preparation kept), after a confirmation. Not while a
    // game runs, which has those files open.
    constexpr u64 OcarinaOfTime = 0x0400486024DEC000ULL;
    const auto delete_shader_cache = [this](u64 program_id) {
        const QString title = tr("Delete Shader Cache");
        if (emulation_running || boot_in_progress) {
            QMessageBox::information(this, title, tr("Stop the game first."));
            return;
        }
        QMessageBox box(QMessageBox::Warning, title,
                        program_id == OcarinaOfTime ? tr("Delete OoT's shader cache?")
                                                    : tr("Delete this game's shader cache?"),
                        QMessageBox::NoButton, this);
        box.setInformativeText(tr("Only if the game crashes or looks wrong because of it. The "
                                  "shaders are prepared again on the next start."));
        QPushButton* remove = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() == remove) {
            QtCommon::Game::RemoveAllTransferableShaderCaches(program_id);
        }
    };

    FritchiiUi::RestructureMenus(
        *ui, *this,
        {.export_log = [this] { OnExportLog(); },
         .whats_new = [this] { FritchiiUi::ShowWhatsNew(this); },
         .delete_shader_cache = [delete_shader_cache] { delete_shader_cache(OcarinaOfTime); }});

    // "What's new" once per version after an update, when nothing else is on screen: no other
    // dialog (first-launch question, update offer, restart note) and no game running.
    const bool used_before = Settings::values.oot_fps_asked.GetValue();
    if (FritchiiUi::ShouldShowWhatsNew(used_before)) {
        auto* timer = new QTimer(this);
        timer->setInterval(1500);
        connect(timer, &QTimer::timeout, this, [this, timer] {
            const bool first_question_pending =
                !launched_with_game && !Settings::values.oot_fps_asked.GetValue();
            if (QApplication::activeModalWidget() != nullptr || first_question_pending ||
                emulation_running || boot_in_progress) {
                return;
            }
            timer->stop();
            timer->deleteLater();
            FritchiiUi::MarkWhatsNewSeen();
            OnSaveConfig();
            // Cervin: "What's new" no longer opens by itself after an update (owner 2026-11-24):
            // the update offer shows the notes first, and Help keeps them.
        });
        timer->start();
    } else if (!used_before) {
        OnSaveConfig(); // a first install recorded its version
    }

    // Status bar: the everyday controls stay (60/30 FPS, docked, volume); renderer, accuracy,
    // filter, anti-aliasing and effects move into one Graphics button. The old buttons stay
    // hidden: they still hold the state the rest of the window updates.
    for (QWidget* expert : {static_cast<QWidget*>(renderer_status_button),
                            static_cast<QWidget*>(gpu_accuracy_button),
                            static_cast<QWidget*>(filter_status_button),
                            static_cast<QWidget*>(aa_status_button),
                            static_cast<QWidget*>(post_shader_status_button),
                            static_cast<QWidget*>(refresh_button)}) {
        if (expert) {
            expert->hide();
        }
    }
    multiplayer_state->GetStatusText()->hide();
    // Cervin (owner 2026-11-30): no GRAPHICS button in the status bar ("it's no use"): the
    // same choices are in Settings > Graphics.
    // Cervin (owner 2026-11-30): the status bar drawn in Qt Quick over the classic widgets.
    if (!qEnvironmentVariableIsSet("CERVIN_WIDGET_HOME")) {
        FritchiiUi::QuickStatusBar::Install(statusBar());
    }

    // Home screen and rail.
    FritchiiUi::HomeHooks home{
        .play = [this](const QString& path, u64 program_id) { OnGameListLoadFile(path, program_id); },
        .add_folder = [this] { OnGameListAddDirectory(); },
        .open_settings = [this] { OnConfigure(); },
        .game_settings =
            [this](u64 program_id, const std::string& path) {
                OpenPerGameConfiguration(program_id, path);
            },
        .delete_shader_cache = delete_shader_cache,
        .game_menu =
            [this](QMenu& menu, u64 program_id, const std::string& path) {
                game_list->AddGameMenu(menu, program_id, path);
            },
        .game_list_empty = [this] { return game_list->IsEmpty(); },
        .single_window = [this] { return ui->action_Single_Window_Mode->isChecked(); },
        .emulation_running = [this] { return emulation_running; },
        .model = game_list->GetModel(),
        .help_menu = ui->menu_Help,
        .network_menu = ui->menu_Multiplayer,
        // Cervin (owner 2026-11-30): no Multiplayer here, it has its own rail button.
        .classic_menus = {ui->menu_File, ui->menu_Emulation, ui->menu_View, ui->menu_Tools,
                          ui->menu_Help},
        // Cervin: the home page's quick settings read and write the game's own settings, as
        // OpenPerGameConfiguration does, while no game runs.
        .save_settings =
            [this] {
                OnSaveConfig();
                // Settings over a running game: the change reaches it, as the classic dialog's OK.
                if (emulation_running && QtCommon::system) {
                    UpdateStatusButtons();
                    QtCommon::system->ApplySettings();
                }
            },
        .games_changed =
            [this] {
                game_list->PopulateAsync(UISettings::values.game_dirs);
                OnSaveConfig();
            },
        .open_controls = [this](int player) { OnConfigureControls(player); },
        // Cervin (owner 2026-11-30): a player's controls as a page inside Settings, not the
        // classic Settings window.
        .controls_page =
            [this](int player, std::function<void()> close) -> QWidget* {
                return new FritchiiUi::ControllerPage(
                    nullptr, player, input_subsystem.get(), QtCommon::system->HIDCore(),
                    QtCommon::system->IsPoweredOn(),
                    [this] {
                        config->SaveAllValues();
                        controller_dialog->refreshConfiguration();
                        UpdateStatusButtons();
                    },
                    std::move(close));
            },
        .hotkeys_changed =
            [this] {
                hotkey_registry.SaveHotkeys();
                InitializeHotkeys();
                OnSaveConfig();
            },
        .language_changed = [this](const QString& locale) { OnLanguageChanged(locale); },
        .hotkeys = &hotkey_registry,
        .with_game_settings =
            [this](u64 program_id, const std::function<bool()>& change) {
                if (emulation_running || QtCommon::system->IsPoweredOn() || program_id == 0) {
                    return;
                }
                Settings::SetConfiguringGlobal(false);
                {
                    QtConfig game_config(fmt::format("{:016X}", program_id),
                                         Config::ConfigType::PerGameConfig);
                    // Cervin (owner 2026-12-06: "il ne faut pas l'imposer"): Mario Kart World's
                    // recommended settings are no longer applied at every start. A game that
                    // still has them on gets them written into its own settings once, then
                    // turned off: from there each one is an ordinary value the player can change.
                    auto& v = Settings::values;
                    const bool migrate = program_id == Settings::MarioKartWorldProgramId &&
                                         v.mkw_recommended.GetValue();
                    if (migrate) {
                        Settings::SetMarioKartWorldRecommendedSettings(v, false);
                        v.mkw_recommended.SetValue(false);
                        v.mkw_recommended.SetGlobal(true);
                        LOG_INFO(Frontend, "Mario Kart World: recommended settings written into "
                                           "its own settings, no longer applied at each start");
                    }
                    if (change() || migrate) {
                        game_config.SaveAllValues();
                    }
                }
                Settings::RestoreGlobalState(false);
                Settings::SetConfiguringGlobal(true);
            },
    };
    fritchii_home = new FritchiiUi::Home(this, ui->horizontalLayout, game_list,
                                         game_list_placeholder, std::move(home));
    connect(this, &MainWindow::EmulationStarting, fritchii_home,
            &FritchiiUi::Home::OnEmulationStarting);
    connect(this, &MainWindow::EmulationStopping, fritchii_home,
            &FritchiiUi::Home::OnEmulationStopping);

    // In-game controls: Escape and its menu only (owner 2026-11-30: the strip at the top of the
    // game is gone); a hint says so for a few seconds when a game starts (below).

    // Escape in a game: the quick menu over it (Cervin 2026-11-29).
    fritchii_quick_menu = new FritchiiUi::QuickMenu(
        this,
        {.render = [this] { return static_cast<QWidget*>(render_window); },
         .running = [] { return QtCommon::emu_thread && QtCommon::emu_thread->IsRunning(); },
         .game =
             [this]() -> std::pair<QString, QPixmap> {
                 if (fritchii_home == nullptr || !QtCommon::system) {
                     return {};
                 }
                 const auto game = fritchii_home->FindGame(
                     QtCommon::system->GetApplicationProcessProgramID());
                 return game ? std::pair{game->title, game->icon} : std::pair<QString, QPixmap>{};
             },
         .pause = ui->action_Pause,
         .screenshot = ui->action_Capture_Screenshot,
         .game_settings = ui->action_Configure_Current_Game,
         .settings = ui->action_Configure,
         .fullscreen = ui->action_Fullscreen,
         .performance = ui->action_Show_Performance_Overlay,
         .restart = ui->action_Restart,
         .stop = ui->action_Stop});
    connect(this, &MainWindow::EmulationStopping, fritchii_quick_menu,
            &FritchiiUi::QuickMenu::Dismiss);
    connect(this, &MainWindow::EmulationStarting, fritchii_quick_menu, [this] {
        QTimer::singleShot(4000, fritchii_quick_menu, &FritchiiUi::QuickMenu::ShowHint);
    });

    // "Preparing shaders" before the game starts when its precompiled pipelines need preparing.
    auto* gate = new FritchiiUi::PrecompileGate(
        this, statusBar(),
        {.pause =
             [this] {
                 LOG_INFO(Frontend, "Pausing: shader preparation");
                 OnPauseGame();
             },
         .resume = [this] { OnStartGame(); },
         .game_name = [] {
             return QtCommon::system &&
                            QtCommon::system->GetApplicationProcessProgramID() == OcarinaOfTime
                        ? QStringLiteral("OoT")
                        : tr("the game");
         }});
    connect(this, &MainWindow::EmulationStarting, gate,
            &FritchiiUi::PrecompileGate::OnEmulationStarting);
    connect(this, &MainWindow::EmulationStopping, gate,
            &FritchiiUi::PrecompileGate::OnEmulationStopping);

    // Cervin: NVIDIA's shader cache for Cervin.exe (asked once, at the home screen only).
    QTimer::singleShot(3000, this, [this] {
        if (!QtCommon::system->IsPoweredOn()) {
            FritchiiUi::OfferNvidiaShaderCache(this);
        }
    });
    // Cervin test hook: CERVIN_TEST_SETTINGS=N opens Settings N times (each closes itself, see
    // OnConfigure) and quits, to time them without anyone at the screen.
    if (const char* runs = std::getenv("CERVIN_TEST_SETTINGS"); runs && std::atoi(runs) > 0) {
        const int count = std::atoi(runs);
        QTimer::singleShot(5000, this, [this, count] {
            for (int i = 0; i < count; ++i) {
                OnConfigure();
            }
            close();
        });
    }
    // Cervin test hook: CERVIN_TEST_MULTIPLAYER_SHOT=<folder> opens the public rooms, Create Room
    // and Join by Address pages one after the other, saves each as <folder>/<page>.png and quits.
    if (const char* shot = std::getenv("CERVIN_TEST_MULTIPLAYER_SHOT"); shot && shot[0] != 0) {
        const QString folder = QString::fromLocal8Bit(shot);
        QTimer::singleShot(5000, this, [this, folder] {
            const std::array<std::pair<QAction*, QString>, 3> pages{{
                {ui->action_View_Lobby, QStringLiteral("Lobby")},
                {ui->action_Start_Room, QStringLiteral("HostRoom")},
                {ui->action_Connect_To_Room, QStringLiteral("DirectConnect")},
            }};
            int delay = 0;
            for (const auto& [action, name] : pages) {
                QTimer::singleShot(delay, this, [action] { action->trigger(); });
                QTimer::singleShot(delay + 2500, this, [this, folder, name] {
                    for (QDialog* const page : findChildren<QDialog*>(name)) {
                        if (page->isVisible()) {
                            page->grab().save(folder + QLatin1Char('/') + name +
                                              QStringLiteral(".png"));
                            page->reject();
                        }
                    }
                });
                delay += 3500;
            }
            QTimer::singleShot(delay + 500, this, &QWidget::close);
        });
    }
    // Cervin test hook: CERVIN_TEST_CONTROLLER_PAGE=<file.png> saves player 1's controls page
    // (as Settings shows it, closed unsaved) and quits.
    if (const char* shot = std::getenv("CERVIN_TEST_CONTROLLER_PAGE"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(5000, this, [this, file] {
            auto* const page = new FritchiiUi::ControllerPage(
                nullptr, 0, input_subsystem.get(), QtCommon::system->HIDCore(), false, {}, {});
            page->setAttribute(Qt::WA_DontShowOnScreen);
            page->resize(1280, 860);
            page->show();
            QTimer::singleShot(1500, this, [this, page, file] {
                page->grab().save(file);
                delete page;
                close();
            });
        });
    }
    // Cervin test hook: CERVIN_TEST_QUICK_MENU=<file.png> saves the in-game menu (no game) and
    // quits.
    if (const char* shot = std::getenv("CERVIN_TEST_QUICK_MENU"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(8000, this, [this, file] {
            resize(1440, 900);
            QTimer::singleShot(800, this, [this, file] {
                fritchii_quick_menu->SavePreview(geometry(), file);
                QTimer::singleShot(2000, this, &QWidget::close);
            });
        });
    }
    // Cervin test hook: CERVIN_TEST_CHROME=<prefix>: the window with its Qt Quick rail
    // (<prefix>-home.png), the status bar with sample values (-status.png), the loading screen
    // (-loading.png) and a one-menu panel (-single.png), then quits.
    if (const char* shot = std::getenv("CERVIN_TEST_CHROME"); shot && shot[0] != 0) {
        const QString prefix = QString::fromLocal8Bit(shot);
        QTimer::singleShot(7000, this, [this, prefix] {
            resize(1440, 900);
            QTimer::singleShot(800, this, [this, prefix] {
                grab().save(prefix + QStringLiteral("-home.png"));
                statusBar()->show();
                game_fps_label->setText(tr("Game: %1 FPS").arg(60));
                emu_speed_label->setText(QStringLiteral("Speed: 100%"));
                emu_frametime_label->setText(QStringLiteral("Frame: 16.6 ms"));
                for (QLabel* const label : {game_fps_label, emu_speed_label, emu_frametime_label}) {
                    label->show();
                }
                QTimer::singleShot(1200, this, [this, prefix] {
                    statusBar()->grab().save(prefix + QStringLiteral("-status.png"));
                    loading_screen->show();
                    loading_screen->OnLoadProgress(VideoCore::LoadCallbackStage::Build, 120, 400);
                    QTimer::singleShot(900, this, [this, prefix] {
                        loading_screen->grab().save(prefix + QStringLiteral("-loading.png"));
                        loading_screen->hide();
                        auto* popup = new FritchiiUi::QuickMenuPopup(this, {ui->menu_Help});
                        popup->SavePreview(0, {}, prefix + QStringLiteral("-single.png"));
                        QTimer::singleShot(1500, this, &QWidget::close);
                    });
                });
            });
        });
    }
    // Cervin test hook: CERVIN_TEST_MENU_POPUP=<file.png>: the rail's Menu panel (menu
    // CERVIN_TEST_MENU_SECTION, submenu CERVIN_TEST_MENU_SUBMENU opened), saved, then quits.
    if (const char* shot = std::getenv("CERVIN_TEST_MENU_POPUP"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(7000, this, [this, file] {
            const int section = qEnvironmentVariableIntValue("CERVIN_TEST_MENU_SECTION");
            const QString submenu = qEnvironmentVariable("CERVIN_TEST_MENU_SUBMENU");
            if (auto* const popup =
                    findChild<FritchiiUi::QuickMenuPopup*>(QStringLiteral("CervinMenuPopup"))) {
                popup->SavePreview(section, submenu, file);
            }
            QTimer::singleShot(2500, this, &QWidget::close);
        });
    }
    // Cervin test hook: CERVIN_TEST_ROOM_VIEW=<file.png>: the room's Qt Quick view with sample
    // messages (no room joined), saved, then quits.
    if (const char* shot = std::getenv("CERVIN_TEST_ROOM_VIEW"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(6000, this, [this, file] {
            // CERVIN_TEST_ROOM_VIEW_WIDTH: another width (480: the panel beside a game).
            const int width = qEnvironmentVariableIntValue("CERVIN_TEST_ROOM_VIEW_WIDTH") > 0
                                  ? qEnvironmentVariableIntValue("CERVIN_TEST_ROOM_VIEW_WIDTH")
                                  : 1100;
            auto* holder = new QWidget(this, Qt::Window);
            holder->resize(width, 640);
            auto* bridge = new FritchiiUi::QuickRoomBridge(holder);
            if (QQuickWidget* const view = bridge->MakeView(holder)) {
                view->setGeometry(0, 0, width, 640);
                FritchiiUi::QuickRoomBridge::Post({{QStringLiteral("kind"), QStringLiteral("status")},
                                                   {QStringLiteral("time"), QStringLiteral("21:04")},
                                                   {QStringLiteral("text"), QStringLiteral("Connected")}});
                for (const auto& [name, text, ping] :
                     {std::tuple{QStringLiteral("Lucas"), QStringLiteral("On fait une Survie ?"), false},
                      std::tuple{QStringLiteral("Manon"), QStringLiteral("Go !"), false},
                      std::tuple{QStringLiteral("Sami"), QStringLiteral("@Alex tu viens ?"), true}}) {
                    FritchiiUi::QuickRoomBridge::Post(
                        {{QStringLiteral("kind"), QStringLiteral("chat")},
                         {QStringLiteral("time"), QStringLiteral("21:05")},
                         {QStringLiteral("name"), name},
                         {QStringLiteral("text"), text},
                         {QStringLiteral("ping"), ping},
                         {QStringLiteral("color"), QStringLiteral("#f59e0b")}});
                }
                holder->show();
                QTimer::singleShot(1200, this, [this, holder, view, file] {
                    view->grabFramebuffer().save(file);
                    close();
                });
            } else {
                close();
            }
        });
    }
    // Cervin test hook: CERVIN_TEST_SETTINGS_PAGES=<prefix>: every Qt Quick Settings page
    // (Graphics to Shortcuts), each saved as <prefix>-<page>.png, then quits.
    if (const char* shot = std::getenv("CERVIN_TEST_SETTINGS_PAGES"); shot && shot[0] != 0) {
        const QString prefix = QString::fromLocal8Bit(shot);
        QTimer::singleShot(7000, this, [this, prefix] {
            resize(1440, 1400);
            fritchii_home->OpenSettingsPage();
            auto* const bridge = findChild<FritchiiUi::QuickSettingsBridge*>();
            if (bridge == nullptr) {
                close();
                return;
            }
            for (int page = 0; page <= 9; ++page) {
                QTimer::singleShot((page + 1) * 1200, this, [this, bridge, prefix, page] {
                    bridge->SetCategory(page);
                    QTimer::singleShot(700, this, [this, prefix, page] {
                        grab().save(prefix + QStringLiteral("-%1.png").arg(page));
                    });
                });
            }
            QTimer::singleShot(13500, this, &QWidget::close);
        });
    }
    // Cervin test hook: CERVIN_TEST_SETTINGS_OVERLAY=<file.png>: Settings as they open over a
    // game (no game needed), then Back to the game: <file> and quits.
    if (const char* shot = std::getenv("CERVIN_TEST_SETTINGS_OVERLAY"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(8000, this, [this, file] {
            resize(1440, 900);
            QWidget* const overlay = fritchii_home->TestSettingsOverlay();
            QTimer::singleShot(1500, this, [this, file, overlay] {
                if (overlay != nullptr) {
                    overlay->grab().save(file);
                    LOG_INFO(Frontend, "Test: overlay {}x{} shown={}", overlay->width(),
                             overlay->height(), overlay->isVisible());
                }
                auto* const bridge = findChild<FritchiiUi::QuickSettingsBridge*>();
                if (bridge == nullptr || overlay == nullptr) {
                    close();
                    return;
                }
                // Then player 1's controls there (<file>-controls.png), closed unsaved: a click on
                // its Configure button, which a running game must not grey out.
                bridge->SetCategory(5);
                QTimer::singleShot(1000, this, [overlay, file] {
                    auto* const view = overlay->findChild<QQuickWidget*>(
                        QStringLiteral("CervinSettingsOverlayView"));
                    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                        if (item->objectName() == QStringLiteral("configurePlayer0")) {
                            return item;
                        }
                        for (QQuickItem* const child : item->childItems()) {
                            if (QQuickItem* const found = find(child)) {
                                return found;
                            }
                        }
                        return static_cast<QQuickItem*>(nullptr);
                    };
                    QQuickItem* const button =
                        view && view->rootObject() ? find(view->rootObject()) : nullptr;
                    overlay->grab().save(
                        QString{file}.replace(QStringLiteral(".png"), QStringLiteral("-players.png")));
                    LOG_INFO(Frontend, "Test: Configure button found={}, enabled={}",
                             button != nullptr, button != nullptr && button->isEnabled());
                    if (button == nullptr) {
                        return;
                    }
                    const QPointF at =
                        button->mapToScene({button->width() / 2, button->height() / 2});
                    for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                        QMouseEvent event{type, at, view->mapToGlobal(at), Qt::LeftButton,
                                          type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                                           : Qt::NoButton,
                                          Qt::NoModifier};
                        QApplication::sendEvent(view, &event);
                    }
                });
                QTimer::singleShot(3000, this, [this, file, overlay, bridge] {
                    const auto controls = [overlay] {
                        return overlay->findChild<QWidget*>(
                            QStringLiteral("CervinControllerPage"));
                    };
                    auto* const pad =
                        QtCommon::system->HIDCore().GetEmulatedController(
                            Core::HID::NpadIdType::Player1);
                    overlay->grab().save(QString{file}.replace(
                        QStringLiteral(".png"), QStringLiteral("-controls.png")));
                    LOG_INFO(Frontend, "Test: controls page shown={}, configuring={}",
                             controls() != nullptr && controls()->isVisible(),
                             pad->IsConfiguring());
                    const auto before = pad->GetButtonParam(0).Serialize();
                    pad->SetButtonParam(0, Common::ParamPackage{"engine:keyboard,code:90"});
                    if (auto* const page = overlay->findChild<FritchiiUi::QuickControllerBridge*>()) {
                        page->cancel();
                    }
                    QTimer::singleShot(500, this, [this, file, overlay, bridge, pad, before,
                                                   controls] {
                        overlay->grab().save(QString{file}.replace(
                            QStringLiteral(".png"), QStringLiteral("-after.png")));
                        LOG_INFO(Frontend,
                                 "Test: after Cancel, controls page there={}, configuring={}, "
                                 "button put back={}, Settings shown={}",
                                 controls() != nullptr, pad->IsConfiguring(),
                                 pad->GetButtonParam(0).Serialize() == before,
                                 overlay->isVisible());
                        bridge->goBack();
                        QTimer::singleShot(500, this, [this, overlay] {
                            LOG_INFO(Frontend, "Test: after Back, overlay shown={}",
                                     overlay->isVisible());
                            close();
                        });
                    });
                });
            });
        });
    }
    // Cervin test hook: CERVIN_TEST_QUICK_SETTINGS=<file.png>: the Qt Quick Settings (global, then
    // for Mario Kart World as <file>-game.png) and quits.
    if (const char* shot = std::getenv("CERVIN_TEST_QUICK_SETTINGS"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        // CERVIN_TEST_QUICK_SETTINGS_CATEGORY=<n>: that page instead of Graphics (1: Games).
        const auto category = [this] {
            const char* value = std::getenv("CERVIN_TEST_QUICK_SETTINGS_CATEGORY");
            if (value == nullptr || value[0] == 0) {
                return;
            }
            if (auto* const bridge = findChild<FritchiiUi::QuickSettingsBridge*>()) {
                bridge->SetCategory(std::atoi(value));
                // CERVIN_TEST_QUICK_SETTINGS_SEARCH=<text>: only the rows that match.
                if (const char* text = std::getenv("CERVIN_TEST_QUICK_SETTINGS_SEARCH");
                    text != nullptr && text[0] != 0) {
                    bridge->SetSearch(QString::fromLocal8Bit(text));
                }
            }
            // CERVIN_TEST_QUICK_SETTINGS_DETAILS=<name>|<name>: those rows' details open.
            const char* names = std::getenv("CERVIN_TEST_QUICK_SETTINGS_DETAILS");
            if (names == nullptr || names[0] == 0) {
                return;
            }
            QVariantMap open;
            for (const QString& name : QString::fromLocal8Bit(names).split(QLatin1Char('|'))) {
                open[name] = true;
            }
            for (QQuickWidget* const quick : findChildren<QQuickWidget*>()) {
                if (QQuickItem* const root = quick->rootObject();
                    root != nullptr && root->property("openDetails").isValid()) {
                    root->setProperty("openDetails", open);
                }
            }
        };
        QTimer::singleShot(8000, this, [this, file, category] {
            resize(1440, 900);
            fritchii_home->OpenSettingsPage();
            category();
            QTimer::singleShot(1500, this, [this, file, category] {
                grab().save(file);
                fritchii_home->OpenSettingsPage(Settings::MarioKartWorldProgramId);
                category();
                QTimer::singleShot(1500, this, [this, file] {
                    grab().save(QString(file).replace(QStringLiteral(".png"),
                                                      QStringLiteral("-game.png")));
                    close();
                });
            });
        });
    }
    // Cervin test hook: CERVIN_TEST_HOME_TOUR=<prefix>: the home screen as a player uses it (choose
    // a game, its quick settings, drop CERVIN_TEST_PHOTO on a cover and on the background, the
    // Photos panel, the list, a narrow window, Settings and back), a picture and a log line of
    // each, then quits. With CERVIN_TEST_PHOTOS_DIR: it changes photos.
    if (const char* shot = std::getenv("CERVIN_TEST_HOME_TOUR"); shot && shot[0] != 0) {
        const QString prefix = QString::fromLocal8Bit(shot);
        const QString photo = qEnvironmentVariable("CERVIN_TEST_PHOTO");
        QTimer::singleShot(7000, this, [this, prefix, photo] {
            auto* const bridge = findChild<FritchiiUi::QuickHomeBridge*>();
            QQuickWidget* view = nullptr;
            for (QQuickWidget* const candidate : findChildren<QQuickWidget*>()) {
                if (candidate->source().fileName() == QStringLiteral("HomeView.qml")) {
                    view = candidate;
                }
            }
            if (bridge == nullptr || view == nullptr || view->rootObject() == nullptr) {
                LOG_ERROR(Frontend, "Test: no home view");
                close();
                return;
            }
            QQuickItem* const root = view->rootObject();
            const auto state = [this, bridge, root](const char* step) {
                const QVariantMap hero = bridge->Hero();
                LOG_INFO(Frontend,
                         "Test: {}: game '{}', background {} at {}, own cover {}, common {}, "
                         "album {}, bar label '{}', panel {}",
                         step, hero[QStringLiteral("title")].toString().toStdString(),
                         hero[QStringLiteral("background")].toString().section(QLatin1Char('/'), -1)
                             .toStdString(),
                         hero[QStringLiteral("position")].toInt(),
                         hero[QStringLiteral("ownCover")].toBool(),
                         hero[QStringLiteral("common")].toBool(),
                         hero[QStringLiteral("album")].toList().size(),
                         hero[QStringLiteral("label")].toString().toStdString(),
                         root->property("photosOpen").toBool());
                for (QDialog* const page : findChildren<QDialog*>()) {
                    if (page->isVisible()) {
                        const QRect at = page->geometry();
                        LOG_INFO(Frontend, "Test: page {} window {} at {},{} {}x{}",
                                 page->objectName().toStdString(), page->isWindow(), at.x(), at.y(),
                                 at.width(), at.height());
                    }
                }
                for (QWidget* const child : findChildren<QWidget*>()) {
                    if (child->isVisible() && child->testAttribute(Qt::WA_NativeWindow)) {
                        LOG_INFO(Frontend, "Test: native {} {}",
                                 child->metaObject()->className(), child->objectName().toStdString());
                    }
                }
                const QRect middle = centralWidget()->geometry();
                LOG_INFO(Frontend, "Test: window {}x{}, central {},{} {}x{}", width(), height(),
                         middle.x(), middle.y(), middle.width(), middle.height());
            };
            const auto mouse = [view](QPointF at, QEvent::Type type) {
                QMouseEvent event{type, at, view->mapToGlobal(at), Qt::LeftButton,
                                  type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                                  Qt::NoModifier};
                QApplication::sendEvent(view, &event);
            };
            const auto click = [mouse](QPointF at) {
                mouse(at, QEvent::MouseButtonPress);
                mouse(at, QEvent::MouseButtonRelease);
            };
            // The library's covers, as the view laid them out.
            const auto cover = [root](int index) {
                std::vector<QQuickItem*> found;
                const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                    if (item->property("artTitle").isValid()) {
                        found.push_back(item);
                    }
                    for (QQuickItem* const child : item->childItems()) {
                        walk(child);
                    }
                };
                walk(root);
                return index < static_cast<int>(found.size())
                           ? found[static_cast<size_t>(index)]->mapToScene({40, 40})
                           : QPointF{-1, -1};
            };
            const auto drop = [view, photo](QPointF at) {
                QMimeData mime;
                mime.setUrls({QUrl::fromLocalFile(photo)});
                QDragEnterEvent enter{at.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton,
                                      Qt::NoModifier};
                QApplication::sendEvent(view, &enter);
                QDragMoveEvent move{at.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton,
                                    Qt::NoModifier};
                QApplication::sendEvent(view, &move);
                QDropEvent event{at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier};
                QApplication::sendEvent(view, &event);
            };
            auto steps = std::make_shared<std::vector<std::pair<const char*, std::function<void()>>>>();
            *steps = {
                {"start", [this] { resize(1920, 1040); }},
                {"choose", [click, cover] { click(cover(0)); }},
                {"quick", [root] { root->setProperty("quickOpen", true); }},
                {"drop-cover", [root, drop, cover] {
                     root->setProperty("quickOpen", false);
                     drop(cover(1));
                 }},
                {"drop-background", [drop] { drop({900, 200}); }},
                {"panel", [root] { root->setProperty("photosOpen", true); }},
                {"position", [bridge] { bridge->setPosition(80); }},
                {"common", [bridge] { bridge->setCommon(true); }},
                {"other-game", [bridge] {
                     bridge->select(bridge->Games().last().toMap()[QStringLiteral("path")].toString());
                 }},
                {"common-off", [bridge] { bridge->setCommon(false); }},
                {"back-to-first", [root, click, cover] {
                     root->setProperty("photosOpen", false);
                     click(cover(0));
                 }},
                {"remove", [bridge] {
                     const QVariantList album = bridge->Hero()[QStringLiteral("album")].toList();
                     if (!album.isEmpty()) {
                         bridge->removePhoto(album.first().toMap()[QStringLiteral("name")].toString());
                     }
                 }},
                {"list", [bridge] { bridge->SetList(true); }},
                {"narrow", [this, bridge] {
                     bridge->SetList(false);
                     resize(1000, 700);
                 }},
                {"multiplayer-first", [this] {
                     resize(1440, 900);
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(1);
                     }
                 }},
                {"settings", [this] {
                     fritchii_home->OpenSettingsPage();
                 }},
                {"multiplayer", [this] {
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(1);
                     }
                 }},
                {"home-between", [this] {
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(0);
                     }
                 }},
                {"multiplayer-from-home", [this] {
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(1);
                     }
                 }},
                {"settings-from-multiplayer", [this] {
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(2);
                     }
                 }},
                {"home-again", [this] {
                     if (auto* const rail = findChild<FritchiiUi::QuickRailBridge*>()) {
                         rail->click(0);
                     }
                 }},
            };
            auto* const timer = new QTimer(this);
            connect(timer, &QTimer::timeout, this,
                    [this, timer, steps, state, prefix, at = size_t{0}]() mutable {
                        if (at > 0) {
                            const char* const name = (*steps)[at - 1].first;
                            state(name);
                            grab().save(prefix + QStringLiteral("-%1-%2.png")
                                                     .arg(at, 2, 10, QLatin1Char('0'))
                                                     .arg(QLatin1String(name)));
                        }
                        if (at == steps->size()) {
                            timer->stop();
                            close();
                            return;
                        }
                        (*steps)[at++].second();
                    });
            timer->start(1300);
        });
    }
    // Cervin test hook: CERVIN_TEST_HOME_SHOT=<file.png> saves the window (the home screen) once
    // the game list has loaded, and quits.
    if (const char* shot = std::getenv("CERVIN_TEST_HOME_SHOT"); shot && shot[0] != 0) {
        const QString file = QString::fromLocal8Bit(shot);
        QTimer::singleShot(8000, this, [this, file] {
            resize(1440, 900);
            QTimer::singleShot(1500, this, [this, file] {
                grab().save(file);
                // CERVIN_TEST_GAME_PAGE=1: then the first cover's game page, as <file>-game.png.
                if (const char* game = std::getenv("CERVIN_TEST_GAME_PAGE"); game && game[0] == '1') {
                    for (QWidget* const card : findChildren<QWidget*>(QStringLiteral("CervinGameCard"))) {
                        QMouseEvent press(QEvent::MouseButtonRelease, QPointF(10, 10),
                                          QPointF(10, 10), Qt::LeftButton, Qt::NoButton,
                                          Qt::NoModifier);
                        QApplication::sendEvent(card, &press);
                        break;
                    }
                    // The Qt Quick home screen: its first game.
                    // CERVIN_TEST_GAME_MATCH=<text>: the first game whose entry holds that text.
                    if (auto* const bridge = findChild<FritchiiUi::QuickHomeBridge*>();
                        bridge != nullptr && !bridge->Games().isEmpty()) {
                        QVariantMap pick = bridge->Games().first().toMap();
                        if (const char* match = std::getenv("CERVIN_TEST_GAME_MATCH"); match && match[0]) {
                            bool found = false;
                            for (const QVariant& entry : bridge->Games()) {
                                const QVariantMap map = entry.toMap();
                                for (const QVariant& value : map) {
                                    found = found || value.toString().contains(
                                                         QString::fromLocal8Bit(match),
                                                         Qt::CaseInsensitive);
                                }
                                if (found) {
                                    pick = map;
                                    break;
                                }
                            }
                        }
                        bridge->openGame(pick.value(QStringLiteral("path")).toString());
                    }
                    QTimer::singleShot(1500, this, [this, file] {
                        // CERVIN_TEST_GAME_VIEW=symptom=1,theme=0,onlyOwn=1,door=2,scroll=900:
                        // the page's state before the shot (door is remembered: restore the
                        // config after the test).
                        if (const char* state = std::getenv("CERVIN_TEST_GAME_VIEW"); state && state[0]) {
                            for (const QString& pair : QString::fromLocal8Bit(state).split(QLatin1Char(','))) {
                                const QString key = pair.section(QLatin1Char('='), 0, 0);
                                const int number = pair.section(QLatin1Char('='), 1).toInt();
                                // try=<symptom><fix> / undo=<symptom><fix>: the buttons (they
                                // write the game's settings: restore them after the test).
                                if (key == QStringLiteral("door") || key == QStringLiteral("try") ||
                                    key == QStringLiteral("undo")) {
                                    if (auto* const settings = findChild<FritchiiUi::QuickSettingsBridge*>()) {
                                        if (key == QStringLiteral("door")) {
                                            settings->SetGameDoor(number);
                                        } else if (key == QStringLiteral("try")) {
                                            settings->tryFix(number / 10, number % 10);
                                        } else {
                                            settings->undoFix(number / 10, number % 10);
                                        }
                                    }
                                    continue;
                                }
                                for (QQuickWidget* const quick : findChildren<QQuickWidget*>()) {
                                    QQuickItem* const root = quick->rootObject();
                                    if (root == nullptr) {
                                        continue;
                                    }
                                    if (key == QStringLiteral("scroll")) {
                                        if (auto* const flick = root->findChild<QQuickItem*>(QStringLiteral("gameFlick"))) {
                                            flick->setProperty("contentY", number);
                                        }
                                    } else if (root->property("onlyOwn").isValid()) {
                                        root->setProperty(key.toUtf8().constData(),
                                                          key == QStringLiteral("onlyOwn") ? QVariant(number != 0) : QVariant(number));
                                    }
                                }
                            }
                        }
                        QTimer::singleShot(800, this, [this, file] {
                            grab().save(QString(file).replace(QStringLiteral(".png"),
                                                              QStringLiteral("-game.png")));
                            close();
                        });
                    });
                    return;
                }
                close();
            });
        });
    }
}
