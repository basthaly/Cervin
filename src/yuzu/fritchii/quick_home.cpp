// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_home.h"

#include <mutex>

#include <QTimer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickWidget>
#include <QUrl>

#include "common/logging.h"

namespace FritchiiUi {

/// The covers by key, handed to the view's images (the engine may ask from its own thread).
class CoverProvider final : public QQuickImageProvider {
public:
    CoverProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    void Set(const QString& key, const QPixmap& pixmap) {
        std::scoped_lock lock{mutex};
        pixmaps[key] = pixmap;
    }

    QPixmap requestPixmap(const QString& id, QSize* size, const QSize& requested) override {
        const QString key = id.section(QLatin1Char('?'), 0, 0);
        QPixmap pixmap;
        {
            std::scoped_lock lock{mutex};
            if (const auto it = pixmaps.find(key); it != pixmaps.end()) {
                pixmap = it->second;
            }
        }
        if (size != nullptr) {
            *size = pixmap.size();
        }
        if (!pixmap.isNull() && requested.isValid() && requested != pixmap.size()) {
            return pixmap.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return pixmap;
    }

private:
    std::mutex mutex;
    std::map<QString, QPixmap> pixmaps;
};

QuickHomeBridge::QuickHomeBridge(QObject* parent, Hooks hooks_)
    : QObject(parent), hooks{std::move(hooks_)} {}

QQuickWidget* QuickHomeBridge::MakeView(QWidget* parent) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0e, 0x0e, 0x10));
    covers = new CoverProvider;
    view->engine()->addImageProvider(QStringLiteral("cervin"), covers);
    view->rootContext()->setContextProperty(QStringLiteral("home"), this);
    // Qt 6.8 has no QQuickWidget::loadFromModule: the module's file by its resource path.
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/HomeView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Home (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        covers = nullptr;
        return nullptr;
    }
    LOG_INFO(Frontend, "Home: Qt Quick view loaded");
    return view;
}

QString QuickHomeBridge::AddCover(const QString& key, const QPixmap& pixmap) {
    if (covers == nullptr) {
        return {};
    }
    covers->Set(key, pixmap);
    return QStringLiteral("image://cervin/%1?%2").arg(key).arg(version);
}

void QuickHomeBridge::SetData(const QString& greeting_, const QString& summary_,
                              const QVariantList& games_, const QVariantMap& hero_) {
    greeting = greeting_;
    summary = summary_;
    games = games_;
    hero = hero_;
    ++version;
    emit changed();
}

void QuickHomeBridge::SetHeroChoices(const QVariantList& choices, bool running_) {
    hero_choices = choices;
    running = running_;
}

void QuickHomeBridge::setHeroChoice(int choice, int index) {
    if (hooks.set_choice) {
        hooks.set_choice(choice, index);
    }
}

void QuickHomeBridge::play(const QString& path) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.play && !path.isEmpty()) {
            hooks.play(path);
        }
    });
}

void QuickHomeBridge::openGame(const QString& path) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.open_game && !path.isEmpty()) {
            hooks.open_game(path);
        }
    });
}

void QuickHomeBridge::showMenu(const QString& path) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.show_menu && !path.isEmpty()) {
            hooks.show_menu(path);
        }
    });
}

void QuickHomeBridge::addGames() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.add_games) {
            hooks.add_games();
        }
    });
}

void QuickHomeBridge::openSaves() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.open_saves) {
            hooks.open_saves();
        }
    });
}

void QuickHomeBridge::showList() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.show_list) {
            hooks.show_list();
        }
    });
}

} // namespace FritchiiUi
