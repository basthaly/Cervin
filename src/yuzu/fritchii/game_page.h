// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QWidget>

#include "yuzu/fritchii/home.h"

class QButtonGroup;
class QLabel;
class QMainWindow;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;

namespace FritchiiUi {

/// What the home screen knows of the game it opens.
struct GamePageInfo {
    HomeGame game;
    QString meta;   ///< "Last played yesterday · 14 h 20 played in all"
};

/// Cervin (owner 2026-11-29, the "Nouvelle interface" mockup): a game's own page, opened from a
/// cover on the home screen. Its cover, name and play time with Play, Play online and Favorite,
/// then three tabs: the game's settings (DLSS, console mode, speed, shaders, all its settings), its
/// updates, DLC and mods, and its files and tools (the game list's right-click entries as buttons).
class GamePage : public QWidget {
    Q_OBJECT

public:
    GamePage(QMainWindow* window, HomeHooks hooks, std::function<void()> back);

    /// Shows that game (the settings tab first).
    void Open(const GamePageInfo& info);

private:
    void Rebuild();
    QWidget* MakeSettingsTab();
    QWidget* MakeAddOnsTab();
    QWidget* MakeFilesTab();
    void UpdateFavorite();

    QMainWindow* window;
    HomeHooks hooks;
    std::function<void()> back;
    GamePageInfo info;

    QScrollArea* scroll = nullptr;
    QLabel* cover = nullptr;
    QLabel* kicker = nullptr;
    QLabel* title = nullptr;
    QLabel* meta = nullptr;
    QPushButton* favorite = nullptr;
    QButtonGroup* tabs = nullptr;
    QStackedWidget* stack = nullptr;
};

} // namespace FritchiiUi
