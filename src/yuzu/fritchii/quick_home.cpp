// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_home.h"

#include <map>
#include <mutex>

#include <QImage>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickWidget>
#include <QTimer>
#include <QUrl>

#include "common/logging.h"
#include "yuzu/fritchii/home_photos.h"

namespace FritchiiUi {

/// The covers by key, handed to the view's images (the engine may ask from its own thread), and
/// the drawn backgrounds ("peak/<n>").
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
        if (pixmap.isNull() && key.startsWith(QStringLiteral("peak/"))) {
            pixmap = PeakBackground(key.mid(5).toInt(), 1920);
            Set(key, pixmap);
        }
        if (size != nullptr) {
            *size = pixmap.size();
        }
        if (!pixmap.isNull() && requested.isValid() && !requested.isEmpty() &&
            requested != pixmap.size()) {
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

QQuickWidget* QuickHomeBridge::MakeView(QWidget* parent, QObject* rail) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0c, 0x0d, 0x0f));
    covers = new CoverProvider;
    view->engine()->addImageProvider(QStringLiteral("cervin"), covers);
    view->rootContext()->setContextProperty(QStringLiteral("home"), this);
    view->rootContext()->setContextProperty(QStringLiteral("rail"), rail);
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
    // The same cover keeps its address: the view does not load it again.
    const QImage image = pixmap.toImage();
    const size_t content = qHashBits(image.constBits(), static_cast<size_t>(image.sizeInBytes()));
    covers->Set(key, pixmap);
    return QStringLiteral("image://cervin/%1?%2").arg(key).arg(content, 0, 16);
}

void QuickHomeBridge::SetGames(const QString& summary_, const QVariantList& games_) {
    // Unchanged, the covers stay: rebuilt, a second click on one would not be a double click.
    if (summary == summary_ && games == games_) {
        return;
    }
    summary = summary_;
    games = games_;
    emit gamesChanged();
}

void QuickHomeBridge::SetHero(const QVariantMap& hero_, const QVariantList& choices,
                              bool running_) {
    hero = hero_;
    hero_choices = choices;
    running = running_;
    emit heroChanged();
}

void QuickHomeBridge::SetListShown(bool value) {
    if (list != value) {
        list = value;
        emit listChanged();
    }
}

void QuickHomeBridge::SetList(bool value) {
    SetListShown(value);
    if (hooks.set_list) {
        hooks.set_list(value);
    }
}

void QuickHomeBridge::Later(std::function<void()> call) {
    QTimer::singleShot(0, this, std::move(call));
}

void QuickHomeBridge::setHeroChoice(int choice, int index) {
    Later([=, this] { hooks.set_choice(choice, index); });
}

void QuickHomeBridge::play(const QString& path) {
    if (!path.isEmpty()) {
        Later([=, this] { hooks.play(path); });
    }
}

void QuickHomeBridge::select(const QString& path) {
    if (!path.isEmpty()) {
        Later([=, this] { hooks.select(path); });
    }
}

void QuickHomeBridge::openGame(const QString& path) {
    if (!path.isEmpty()) {
        Later([=, this] { hooks.open_game(path); });
    }
}

void QuickHomeBridge::showMenu(const QString& path) {
    if (!path.isEmpty()) {
        Later([=, this] { hooks.show_menu(path); });
    }
}

void QuickHomeBridge::addGames() {
    Later([this] { hooks.add_games(); });
}

void QuickHomeBridge::showList() {
    Later([this] { hooks.show_list(); });
}

void QuickHomeBridge::pickPhotos(const QString& kind) {
    Later([=, this] { hooks.pick_photos(kind); });
}

void QuickHomeBridge::dropPhotos(const QString& path, const QString& kind,
                                 const QStringList& urls) {
    QStringList files;
    for (const QString& url : urls) {
        files.append(QUrl(url).toLocalFile());
    }
    Later([=, this] { hooks.add_photos(path, kind, files); });
}

void QuickHomeBridge::usePhoto(const QString& photo, const QString& kind) {
    Later([=, this] { hooks.use_photo(photo, kind); });
}

void QuickHomeBridge::removePhoto(const QString& photo) {
    Later([=, this] { hooks.remove_photo(photo); });
}

void QuickHomeBridge::setPosition(int position) {
    Later([=, this] { hooks.set_position(position); });
}

void QuickHomeBridge::setCommon(bool on) {
    Later([=, this] { hooks.set_common(on); });
}

} // namespace FritchiiUi
