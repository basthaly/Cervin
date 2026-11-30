// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <map>

#include <QObject>
#include <QPixmap>
#include <QVariant>

class QQuickWidget;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): the home screen in Qt Quick (qml/HomeView.qml). The C++ side gives
/// it the greeting, the games (covers through the "cervin" image provider) and the game to
/// continue, and turns its clicks into the home screen's hooks.
class QuickHomeBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString greeting READ Greeting NOTIFY changed)
    Q_PROPERTY(QString summary READ Summary NOTIFY changed)
    Q_PROPERTY(QVariantList games READ Games NOTIFY changed)
    Q_PROPERTY(QVariantMap hero READ Hero NOTIFY changed)
    Q_PROPERTY(QVariantList heroChoices READ HeroChoices NOTIFY changed)
    Q_PROPERTY(bool running READ Running NOTIFY changed)

public:
    struct Hooks {
        std::function<void(const QString& path)> play;
        std::function<void(const QString& path)> open_game;
        std::function<void(const QString& path)> show_menu;
        std::function<void()> add_games;
        std::function<void()> open_saves;
        std::function<void()> show_list;
        std::function<void(int choice, int index)> set_choice; ///< the hero game's quick setting
    };

    QuickHomeBridge(QObject* parent, Hooks hooks);

    /// The view, or null when it could not load (the widget home screen is used then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);

    /// Everything the view shows: games are maps (title, path, time, seconds, played, favorite,
    /// cover from AddCover), the hero a map (title, path, meta, kicker, cover).
    void SetData(const QString& greeting, const QString& summary, const QVariantList& games,
                 const QVariantMap& hero);
    /// The cover's URL for the view ("image://cervin/<key>?<version>").
    [[nodiscard]] QString AddCover(const QString& key, const QPixmap& pixmap);

    [[nodiscard]] QString Greeting() const { return greeting; }
    [[nodiscard]] QString Summary() const { return summary; }
    [[nodiscard]] QVariantList Games() const { return games; }
    [[nodiscard]] QVariantMap Hero() const { return hero; }
    [[nodiscard]] QVariantList HeroChoices() const { return hero_choices; }
    [[nodiscard]] bool Running() const { return running; }
    /// The hero game's quick settings ({label, options, current}) and whether a game runs.
    void SetHeroChoices(const QVariantList& choices, bool running_);

    Q_INVOKABLE void play(const QString& path);
    Q_INVOKABLE void openGame(const QString& path);
    Q_INVOKABLE void showMenu(const QString& path);
    Q_INVOKABLE void addGames();
    Q_INVOKABLE void openSaves();
    Q_INVOKABLE void showList();
    Q_INVOKABLE void setHeroChoice(int choice, int index);

signals:
    void changed();

private:
    Hooks hooks;
    QString greeting;
    QString summary;
    QVariantList games;
    QVariantMap hero;
    QVariantList hero_choices;
    bool running = false;
    int version = 0;
    class CoverProvider* covers = nullptr; ///< owned by the view's engine
};

} // namespace FritchiiUi
