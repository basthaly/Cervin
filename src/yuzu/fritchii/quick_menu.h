// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>
#include <functional>
#include <utility>

#include <QPixmap>
#include <QWidget>

class MainWindow;
class QAction;
class QFrame;
class QLabel;
class QPushButton;
class QTimer;
class QVBoxLayout;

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
/// A frameless window over the game: the game draws into a native window that covers plain
/// widgets.
class QuickMenu : public QWidget {
    Q_OBJECT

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

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void Rebuild();
    void Follow();
    void OnStats(const Core::PerfStatsResults& results);
    void UpdatePerf();
    QPushButton* Item(const QString& icon, const QString& text, const QString& hint);

    MainWindow* main_window;
    QuickMenuHooks hooks;
    bool resume_on_close = false;

    QFrame* panel = nullptr;
    QVBoxLayout* items = nullptr;
    QLabel* game_icon = nullptr;
    QLabel* game_name = nullptr;
    QLabel* game_state = nullptr;
    QFrame* perf = nullptr;
    QLabel* fps_label = nullptr;
    QLabel* fps_state = nullptr;
    QLabel* frame_label = nullptr;
    QLabel* speed_label = nullptr;
    QWidget* bars = nullptr;
    QLabel* keys = nullptr;
    QTimer* follow_timer = nullptr;
    QWidget* hint = nullptr;

    std::deque<double> samples;   ///< frame rates while the game ran, newest last
    double last_fps = 0;
    double last_frametime_ms = 0;
    double last_speed = 0;
};

} // namespace FritchiiUi
