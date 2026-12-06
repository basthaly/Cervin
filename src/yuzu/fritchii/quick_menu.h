// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>
#include <functional>
#include <utility>

#include <QPixmap>
#include <QVariant>
#include <QWidget>

class MainWindow;
class QAction;
class QQuickWidget;
class QTimer;

namespace Core {
struct PerfStatsResults;
}

namespace FritchiiUi {

struct QuickMenuHooks {
    std::function<QWidget*()> render;                     ///< the game's render widget
    std::function<bool()> running;                        ///< the game runs (not paused)
    std::function<std::pair<QString, QPixmap>()> game;    ///< the running game's name and icon
    QAction* pause = nullptr;                             ///< Pause / Continue
    QAction* screenshot = nullptr;
    QAction* game_settings = nullptr;                     ///< Configure Current Game
    QAction* settings = nullptr;
    QAction* fullscreen = nullptr;                        ///< checkable
    QAction* performance = nullptr;                       ///< checkable: the performance overlay
    QAction* restart = nullptr;
    QAction* stop = nullptr;
};

/// Cervin (owner 2026-11-29, the "Nouvelle interface" mockup): Escape during a game opens this menu
/// over it, in place of the menus: Back to the game, Pause, screenshot, the room, Settings,
/// fullscreen, the performance overlay, Restart and Quit, with the frame rate and frame time beside
/// it. It never pauses the game by itself (owner 2026-11-30: an online race goes on); Escape again
/// closes it.
/// A frameless window over the game (the game draws into a native window that covers plain
/// widgets), its content in Qt Quick since 2026-11-30 (qml/EscapeMenu.qml).
class QuickMenu : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QString gameName READ GameName NOTIFY changed)
    Q_PROPERTY(QString gameIcon READ GameIcon NOTIFY changed)
    Q_PROPERTY(bool running READ Running NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ Entries NOTIFY changed)
    Q_PROPERTY(QString keys READ Keys NOTIFY changed)
    Q_PROPERTY(bool hasPerf READ HasPerf NOTIFY perfChanged)
    Q_PROPERTY(int fps READ Fps NOTIFY perfChanged)
    Q_PROPERTY(bool steady READ Steady NOTIFY perfChanged)
    Q_PROPERTY(QString frameTime READ FrameTime NOTIFY perfChanged)
    Q_PROPERTY(QString speed READ Speed NOTIFY perfChanged)
    Q_PROPERTY(QVariantList samples READ Samples NOTIFY perfChanged)

public:
    QuickMenu(MainWindow* main_window, QuickMenuHooks hooks);

    /// Opens the menu, or closes it when open. The game keeps running.
    void Toggle();
    void Open();
    /// Closes the menu.
    void Continue();
    /// The game stopped: the menu goes without touching the game.
    void Dismiss();
    /// "Esc: menu" for a few seconds at the bottom of the game (when a game starts).
    void ShowHint();
    /// Test hook (CERVIN_TEST_QUICK_MENU): the menu over `area` without a game, saved as `file`.
    void SavePreview(const QRect& area, const QString& file);

    [[nodiscard]] QString GameName() const { return game_name; }
    [[nodiscard]] QString GameIcon() const { return game_icon; }
    [[nodiscard]] bool Running() const { return running; }
    [[nodiscard]] QVariantList Entries() const { return entries; }
    [[nodiscard]] QString Keys() const { return keys; }
    [[nodiscard]] bool HasPerf() const { return !samples.empty(); }
    [[nodiscard]] int Fps() const;
    [[nodiscard]] bool Steady() const;
    [[nodiscard]] QString FrameTime() const;
    [[nodiscard]] QString Speed() const;
    [[nodiscard]] QVariantList Samples() const;

    /// An entry of the menu, by its id ("back", "pause", "screenshot", ...).
    Q_INVOKABLE void activate(const QString& id);
    /// Back to the game (Escape, or a click beside the menu).
    Q_INVOKABLE void resume();

signals:
    void changed();
    void perfChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    bool Load();
    void Rebuild();
    void Follow();
    /// The slot beside the menu where the room (or the rooms) shows (owner 2026-12-06).
    [[nodiscard]] QRect Slot() const;
    void CloseSlot();
    void OnStats(const Core::PerfStatsResults& results);

    MainWindow* main_window;
    QuickMenuHooks hooks;
    QQuickWidget* view = nullptr;
    bool load_failed = false;
    QTimer* follow_timer = nullptr;
    QWidget* hint = nullptr;
    bool slot_open = false; ///< the multiplayer pages show beside the menu

    QString game_name;
    QString game_icon; ///< a data URL
    bool running = false;
    QVariantList entries;
    QString keys;

    std::deque<double> samples;   ///< frame rates while the game ran, newest last
    double last_fps = 0;
    double last_frametime_ms = 0;
    double last_speed = 0;
};

} // namespace FritchiiUi
