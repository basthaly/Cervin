// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <QPixmap>
#include <QWidget>
#include "common/common_types.h"

class QBoxLayout;
class QFrame;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QScrollArea;
class QStackedLayout;
class QMainWindow;
class QMenu;
class QPushButton;
class QStandardItemModel;
class QTimer;
class QToolButton;
class QVBoxLayout;

class HotkeyRegistry;

namespace FritchiiUi {

/// A game of the library as the home screen shows it.
struct HomeGame {
    QString title;
    QString path;
    u64 program_id = 0;
    QPixmap icon;
    u64 play_time = 0; ///< seconds
    QString addons;    ///< the game list's add-ons column: updates, DLC, mods, one per line
    bool own_icon = true; ///< false: neither the game nor a file next to it has a picture
};

/// What the home screen asks the main window to do.
struct HomeHooks {
    std::function<void(const QString& path, u64 program_id)> play;
    std::function<void()> add_folder;
    std::function<void()> open_settings;
    std::function<void(u64 program_id, const std::string& path)> game_settings;
    std::function<void(u64 program_id)> delete_shader_cache; ///< after a confirmation
    /// Fills a menu with the game list's own right-click entries for the game (mod folders,
    /// dumps, Remove, Verify Integrity, Configure Game...).
    std::function<void(QMenu& menu, u64 program_id, const std::string& path)> game_menu;
    std::function<bool()> game_list_empty;
    std::function<bool()> single_window;
    std::function<bool()> emulation_running;
    QStandardItemModel* model = nullptr;
    QMenu* help_menu = nullptr;
    QMenu* network_menu = nullptr; ///< Cervin: Multiplayer, behind its own rail button
    QList<QMenu*> classic_menus;  ///< File, Game, View, Tools, Help behind the rail's menu button
    /// Cervin: runs `change` with the game's own settings (its per-game config) loaded into
    /// Settings::values, and saves them when it returns true. Does nothing while a game runs.
    std::function<void(u64 program_id, const std::function<bool()>& change)> with_game_settings;
    /// Cervin: writes the global settings to disk (and applies them), for the Qt Quick Settings.
    std::function<void()> save_settings;
    /// Cervin (2026-11-30), for the Qt Quick Settings pages that were classic.
    std::function<void()> games_changed;            ///< the game folders changed: scan again
    std::function<void(int player)> open_controls;  ///< the classic Controls page, on a player
    /// Cervin (owner 2026-11-30): one player's controls as a page inside Settings; close goes
    /// back to Settings. Empty: open_controls.
    std::function<QWidget*(int player, std::function<void()> close)> controls_page;
    std::function<void()> hotkeys_changed;          ///< save and apply the shortcuts
    std::function<void(const QString& locale)> language_changed;
    HotkeyRegistry* hotkeys = nullptr;
    /// Set by Home itself: the Qt Quick Settings for a game (empty: the classic dialog).
    std::function<void(u64 program_id)> open_game_settings_page;
};

/// The main screen: a left icon rail (Library, Settings, Help, and the classic menus behind a
/// button) and a home page. Cervin: every game as a card in a grid (cover, name, Play and its
/// settings), and beside it the selected game's quick settings (DLSS priority and model, console
/// mode, speed limit), written to that game's own settings. The classic game list stays one click
/// away ("All games"); the main window keeps managing it as before.
class Home : public QObject {
    Q_OBJECT
public:
    Home(QMainWindow* window, QBoxLayout* central, QWidget* game_list, QWidget* placeholder,
         HomeHooks hooks);
    ~Home() override;

    /// A game is starting in the main window: the render view takes the space.
    void OnEmulationStarting();
    /// The library's game with that program ID (as last listed), for the in-game menu.
    [[nodiscard]] std::optional<HomeGame> FindGame(u64 program_id) const;
    /// The Qt Quick Settings (global, or for that game); the classic dialog without them. Over a
    /// running game they open over it (owner 2026-12-06: the in-game Settings were the old ones).
    void OpenSettingsPage(u64 program_id = 0);
    /// A game is stopping: Settings opened over it close.
    void OnEmulationStopping();
    /// Test hook (CERVIN_TEST_SETTINGS_OVERLAY): Settings as over a game, without one.
    QWidget* TestSettingsOverlay() {
        ShowSettingsOverlay();
        return settings_overlay;
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void ShowHome();
    void ShowList();
    void Restore();
    void Refresh();
    /// The cards again, for the search, the tab and the window's width (Cervin 2026-11-29).
    void RebuildGrid();
    /// The "Continue" card at the top: the selected game, its Play button and quick settings.
    void UpdateHero();
    /// A card was clicked: that game goes into the top card.
    void Select(const QString& path);
    /// The quick settings in the top card, for the selected game.
    void RefreshPanel();
    /// Remembers the game that started (for "Continue"), a few seconds after it booted.
    void RecordRunningGame();
    /// The game's own page (Cervin 2026-11-29); ShowHomeView goes back to the covers.
    void OpenGame(const QString& path);
    void ShowHomeView();
    void SyncRail();
    /// Settings in Qt Quick (Cervin 2026-11-30), global or for `program_id`.
    void ShowSettingsView(u64 program_id = 0);
    /// A page opened from Settings (a player's controls), in place of Settings until it closes.
    void ShowSettingsSubPage(QWidget* sub);
    void CloseSettingsSubPage();
    [[nodiscard]] QString GameMeta(const HomeGame& game) const;
    /// The game list's menu for a game (and Play, Delete Shader Cache), at `at`.
    void GameMenu(const QString& path, const QPoint& at);
    /// The Qt Quick home screen's data (Cervin 2026-11-30).
    void PushQuick(const QString& summary_text);
    /// The chosen game: the top of the home screen and its photos.
    void PushHero();
    void SetHeroGame(const HomeGame* game);
    /// Each game's cover: the player's photo, else its icon, else a drawn one (HomePhotos).
    void ApplyPhotos();
    void AddPhotos(const QString& path, const QString& kind, const QStringList& files);
    /// The bar on top (MakeRail) shows on every page but the home screen, which draws it itself
    /// over its picture.
    void SyncTopBar();
    [[nodiscard]] static QString PlayTimeText(u64 seconds);
    [[nodiscard]] static QString AgoText(qint64 seconds);

    QWidget* MakeRail();
    QWidget* MakePage();
    QToolButton* RailButton(const QString& icon, const QString& tip);

    QMainWindow* window;
    QWidget* game_list;
    QWidget* placeholder;
    HomeHooks hooks;

    QWidget* rail = nullptr;
    QWidget* page = nullptr;          ///< the home view and the game page, one at a time
    QStackedLayout* page_stack = nullptr;
    QWidget* home_view = nullptr;
    class GamePage* game_page = nullptr;
    std::unique_ptr<class HomePhotos> photos;
    std::map<QString, int> palettes; ///< each game's drawn landscape, by photo key
    std::map<QString, std::pair<QString, QPixmap>> photo_covers; ///< photo and its square, by key
    class QuickRailBridge* rail_bridge = nullptr;
    bool top_bar = false; ///< the rail is the bar on top (Qt Quick), not the column on the left
    class QuickHomeBridge* quick = nullptr; ///< the Qt Quick home screen, when it loaded
    class QuickGameBridge* quick_game = nullptr; ///< the Qt Quick game page, when it loaded
    QWidget* game_view = nullptr;
    class QuickSettingsBridge* quick_settings = nullptr;
    QWidget* settings_view = nullptr;
    /// Settings over a running game: a window of its own over the main window's centre (a Qt
    /// Quick view can't be drawn over the game's render surface), with its own view.
    QWidget* settings_overlay = nullptr;
    void ShowSettingsOverlay();
    void CloseSettingsOverlay();
    void PlaceSettingsOverlay();
    /// A player's controls over a running game, in place of Settings in that window.
    void ShowOverlaySubPage(QWidget* sub);
    void CloseOverlaySubPage(bool back_to_settings);
    QWidget* overlay_sub = nullptr; ///< ShowOverlaySubPage's page, while it shows
    [[nodiscard]] bool SettingsOverlayShown() const;
    QWidget* settings_sub = nullptr; ///< ShowSettingsSubPage's page, while it shows
    QToolButton* library_button = nullptr;
    QToolButton* settings_button = nullptr;
    class QuickMenuPopup* game_popup = nullptr; ///< a cover's right-click menu
    QWidget* grid_box = nullptr;      ///< The game cards
    QGridLayout* grid = nullptr;
    QFrame* panel = nullptr;          ///< The selected game's quick settings
    QVBoxLayout* panel_layout = nullptr;
    QTimer* refresh_timer = nullptr;
    QTimer* layout_timer = nullptr;
    QScrollArea* scroll = nullptr;
    QLabel* greeting = nullptr;
    QLabel* summary = nullptr;
    QLineEdit* search = nullptr;
    QFrame* hero = nullptr;
    QLabel* hero_cover = nullptr;
    QLabel* hero_kicker = nullptr;
    QLabel* hero_name = nullptr;
    QLabel* hero_meta = nullptr;
    QLabel* empty_note = nullptr;
    std::vector<QWidget*> cards;
    std::vector<HomeGame> games;
    int tab = 0;                      ///< 0 all, 1 played, 2 favourites
    bool hero_picked = false;         ///< the player clicked a card (else: the last game played)

    bool list_mode = false;
    QString hero_path;                ///< The selected game
    QString hero_title;
    u64 hero_id = 0;
};

} // namespace FritchiiUi
