// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>

#include <QObject>
#include <QPointer>
#include <QVariant>

#include "yuzu/fritchii/home.h"

class QAction;
class QMainWindow;
class QMenu;
class QQuickWidget;
class QWidget;

namespace FritchiiUi {

struct QuickChoice;
/// DLSS priority, DLSS model, console mode, speed limit: the game page's and the home screen's
/// quick settings (in that order).
[[nodiscard]] std::vector<QuickChoice> GameQuickChoices();

/// Cervin (owner 2026-11-30): a game's page in Qt Quick (qml/GameView.qml), opened from a cover
/// on the home screen. The C++ side gives it the game, its quick settings and the game list's
/// right-click entries, and does what its buttons ask.
class QuickGameBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ Title NOTIFY changed)
    Q_PROPERTY(QString kicker READ Kicker NOTIFY changed)
    Q_PROPERTY(QString meta READ Meta NOTIFY changed)
    Q_PROPERTY(QString cover READ Cover NOTIFY changed)
    Q_PROPERTY(bool favorite READ Favorite NOTIFY changed)
    Q_PROPERTY(bool running READ Running NOTIFY changed)
    Q_PROPERTY(bool recommended READ Recommended NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ Choices NOTIFY changed)
    Q_PROPERTY(QStringList addons READ Addons NOTIFY changed)
    Q_PROPERTY(QVariantList actions READ Actions NOTIFY changed)
    /// The game's own options (Settings > Games), as Settings' rows.
    Q_PROPERTY(QVariantList options READ Options NOTIFY changed)
    /// "This game's settings" (owner 2026-12-06): Settings' bridge (QuickSettingsBridge), with
    /// gameAll, gameSymptoms, gameDuplicates and the recommended settings of this game.
    Q_PROPERTY(QObject* gameSettings READ GameSettings NOTIFY changed)

public:
    /// Where the game's own options come from (Settings in Qt Quick): read them, change one.
    struct OptionSource {
        std::function<QVariantList(u64 program_id)> read;
        std::function<void(u64 program_id, int row, const QVariant& value)> write;
        /// Tells Settings which game's page is open.
        std::function<void(u64 program_id)> page_game;
        QObject* settings = nullptr;
    };
    void SetOptionSource(OptionSource source);
    QuickGameBridge(QObject* parent, QMainWindow* window, HomeHooks hooks,
                    std::function<void()> back);

    /// The view, or null when it could not load (the widget game page is used then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);
    /// Shows that game.
    void Open(const HomeGame& game, const QString& meta);

    [[nodiscard]] QString Title() const { return game.title; }
    [[nodiscard]] QString Kicker() const { return kicker; }
    [[nodiscard]] QString Meta() const { return meta; }
    [[nodiscard]] QString Cover() const { return cover; }
    [[nodiscard]] bool Favorite() const;
    [[nodiscard]] bool Running() const;
    [[nodiscard]] bool Recommended() const { return recommended_offer; }
    [[nodiscard]] QVariantList Choices() const { return choices; }
    [[nodiscard]] QStringList Addons() const { return addons; }
    [[nodiscard]] QVariantList Actions() const { return actions; }
    [[nodiscard]] QVariantList Options() const { return options; }
    [[nodiscard]] QObject* GameSettings() const { return option_source.settings; }

    Q_INVOKABLE void goBack();
    Q_INVOKABLE void play();
    Q_INVOKABLE void playOnline();
    Q_INVOKABLE void toggleFavorite();
    Q_INVOKABLE void setChoice(int choice, int index);
    Q_INVOKABLE void deleteShaderCache();
    Q_INVOKABLE void openAllSettings();
    Q_INVOKABLE void manageSaves();
    Q_INVOKABLE void runAction(int index);
    Q_INVOKABLE void setOption(int row, const QVariant& value);

signals:
    void changed();
    void opened(); ///< the page shows another game, or again: on its settings

private:
    void Reload();

    QMainWindow* window;
    HomeHooks hooks;
    std::function<void()> back;
    HomeGame game;
    QString kicker;
    QString meta;
    QString cover;
    bool recommended_offer = false;
    QVariantList choices;
    QStringList addons;
    QVariantList actions;
    QVariantList options;
    OptionSource option_source;
    std::vector<QPointer<QAction>> action_list;
    QMenu* menu = nullptr; ///< the game list's menu, kept alive for its entries
};

} // namespace FritchiiUi
