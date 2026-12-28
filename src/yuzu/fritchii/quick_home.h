// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QVariant>

class QQuickWidget;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30, redrawn 2026-12-27): the home screen in Qt Quick (qml/HomeView.qml).
/// The C++ side gives it the games (covers through the "cervin" image provider), the chosen game
/// (`hero`: what the top of the screen shows) and its photos, and turns its clicks into the home
/// screen's hooks.
class QuickHomeBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString summary READ Summary NOTIFY gamesChanged)
    Q_PROPERTY(QVariantList games READ Games NOTIFY gamesChanged)
    Q_PROPERTY(QVariantMap hero READ Hero NOTIFY heroChanged)
    Q_PROPERTY(QVariantList heroChoices READ HeroChoices NOTIFY heroChanged)
    Q_PROPERTY(bool running READ Running NOTIFY heroChanged)
    Q_PROPERTY(bool list READ List WRITE SetList NOTIFY listChanged)

public:
    struct Hooks {
        std::function<void(const QString& path)> play;
        std::function<void(const QString& path)> select;
        std::function<void(const QString& path)> open_game;
        std::function<void(const QString& path)> show_menu;
        std::function<void()> add_games;
        std::function<void()> show_list;
        std::function<void(int choice, int index)> set_choice; ///< the hero game's quick setting
        /// Photos of a game (`kind`: "cover", "background" or "album"), of the hero otherwise.
        std::function<void(const QString& kind)> pick_photos;
        std::function<void(const QString& path, const QString& kind, const QStringList& files)>
            add_photos;
        std::function<void(const QString& photo, const QString& kind)> use_photo;
        std::function<void(const QString& photo)> remove_photo;
        std::function<void(int position)> set_position;
        std::function<void(bool on)> set_common;
        std::function<void(bool list)> set_list;
    };

    QuickHomeBridge(QObject* parent, Hooks hooks);

    /// The view, or null when it could not load (the widget home screen is used then). `rail` is
    /// the top bar's bridge: the home screen draws the bar itself, over its picture.
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent, QObject* rail);

    /// The library: maps (title, tags, art, path, time, seconds, favorite, cover from AddCover).
    void SetGames(const QString& summary, const QVariantList& games);
    /// The chosen game: a map (title, tags, path, meta, label, cover, background, position, photo,
    /// ownCover, common, album), its quick settings ({choice, label, options, current}) and
    /// whether a game runs.
    void SetHero(const QVariantMap& hero, const QVariantList& choices, bool running);
    void SetListShown(bool list);
    /// A line shown for a moment at the bottom of the screen.
    void Notice(const QString& text) {
        emit notice(text);
    }
    /// The cover's URL for the view ("image://cervin/<key>?<its content>").
    [[nodiscard]] QString AddCover(const QString& key, const QPixmap& pixmap);

    [[nodiscard]] QString Summary() const {
        return summary;
    }
    [[nodiscard]] QVariantList Games() const {
        return games;
    }
    [[nodiscard]] QVariantMap Hero() const {
        return hero;
    }
    [[nodiscard]] QVariantList HeroChoices() const {
        return hero_choices;
    }
    [[nodiscard]] bool Running() const {
        return running;
    }
    [[nodiscard]] bool List() const {
        return list;
    }
    void SetList(bool value);

    Q_INVOKABLE void play(const QString& path);
    Q_INVOKABLE void select(const QString& path);
    Q_INVOKABLE void openGame(const QString& path);
    Q_INVOKABLE void showMenu(const QString& path);
    Q_INVOKABLE void addGames();
    Q_INVOKABLE void showList();
    Q_INVOKABLE void setHeroChoice(int choice, int index);
    Q_INVOKABLE void pickPhotos(const QString& kind);
    Q_INVOKABLE void dropPhotos(const QString& path, const QString& kind, const QStringList& urls);
    Q_INVOKABLE void usePhoto(const QString& photo, const QString& kind);
    Q_INVOKABLE void removePhoto(const QString& photo);
    Q_INVOKABLE void setPosition(int position);
    Q_INVOKABLE void setCommon(bool on);

signals:
    void gamesChanged();
    void heroChanged();
    void listChanged();
    void notice(const QString& text);
    /// The Photos panel opens (from a game's menu).
    void photosRequested();

private:
    /// After the QML handler that called this has returned: a menu or dialog opened there runs its
    /// own event loop, and a view item deleted meanwhile, with its handler still running, makes Qt
    /// abort (the Mario Kart crash of 2026-11-30).
    void Later(std::function<void()> call);

    Hooks hooks;
    QString summary;
    QVariantList games;
    QVariantMap hero;
    QVariantList hero_choices;
    bool running = false;
    bool list = false;
    class CoverProvider* covers = nullptr; ///< owned by the view's engine
};

} // namespace FritchiiUi
