// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_game.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCoreApplication>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWidget>
#include <QTimer>
#include <QUrl>

#include "common/game_presets.h"
#include "common/logging.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/quick_settings.h"
#include "yuzu/fritchii/saves_window.h"

namespace FritchiiUi {
namespace {

// The game page's strings, with the widget page's translations.
QString Tr(const char* text) {
    return QCoreApplication::translate("FritchiiUi::GamePage", text);
}

} // namespace

std::vector<QuickChoice> GameQuickChoices() {
    using Settings::values;
    std::vector<QuickChoice> list;
    list.push_back(MakeChoice(
        QCoreApplication::translate("FritchiiUi::GamePage", "DLSS priority"),
        {{QCoreApplication::translate("FritchiiUi::GamePage", "Picture (base at 2/3)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Quality)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "Balanced (base at 58%)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Balanced)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "FPS (base at half)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Performance)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "Max FPS (base at a third)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::UltraPerformance)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "Edges only (DLAA): no FPS gain"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Native)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "Auto (from the game's size)"),
          static_cast<u32>(Settings::NvidiaDlssQuality::Automatic)}},
        values.nvidia_dlss_quality));
    list.push_back(MakeChoice(
        QCoreApplication::translate("FritchiiUi::GamePage", "DLSS model"),
        {{QCoreApplication::translate("FritchiiUi::GamePage", "Automatic (recommended)"),
          static_cast<u32>(Settings::DlssPreset::Auto)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "K: the all-rounder"),
          static_cast<u32>(Settings::DlssPreset::K)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "M: for a small base (FPS)"),
          static_cast<u32>(Settings::DlssPreset::M)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "L: 4K from a very small base"),
          static_cast<u32>(Settings::DlssPreset::L)},
         {QCoreApplication::translate("FritchiiUi::GamePage", "J: a bit sharper than K"),
          static_cast<u32>(Settings::DlssPreset::J)}},
        values.nvidia_dlss_preset));
    list.push_back(MakeChoice(
        QCoreApplication::translate("FritchiiUi::GamePage", "Console mode"),
        {{QCoreApplication::translate("FritchiiUi::GamePage", "TV (sharper)"),
          static_cast<u32>(Settings::ConsoleMode::Docked)},
         {QCoreApplication::translate("FritchiiUi::GamePage",
                                      "Handheld (smaller picture, more FPS)"),
          static_cast<u32>(Settings::ConsoleMode::Handheld)}},
        values.use_docked_mode));
    list.push_back(MakeChoice(
        QCoreApplication::translate("FritchiiUi::GamePage", "Speed limit"),
        {{QCoreApplication::translate("FritchiiUi::GamePage", "Normal speed"), 1U},
         {QCoreApplication::translate("FritchiiUi::GamePage", "No limit (fast forward)"), 0U}},
        values.use_speed_limit));
    return list;
}

namespace {

QString CoverUrl(const QPixmap& source) {
    constexpr int size = 360;
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), 32, 32);
        painter.setClipPath(clip);
        if (source.isNull()) {
            painter.fillRect(out.rect(), QColor(0x24, 0x27, 0x2c));
        } else {
            painter.drawPixmap(out.rect(), source);
        }
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    out.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

} // namespace

QuickGameBridge::QuickGameBridge(QObject* parent, QMainWindow* window_, HomeHooks hooks_,
                                 std::function<void()> back_)
    : QObject(parent), window{window_}, hooks{std::move(hooks_)}, back{std::move(back_)} {}

QQuickWidget* QuickGameBridge::MakeView(QWidget* parent) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0c, 0x0d, 0x0f));
    view->rootContext()->setContextProperty(QStringLiteral("game"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/GameView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Game page (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        return nullptr;
    }
    return view;
}

void QuickGameBridge::Open(const HomeGame& game_, const QString& meta_) {
    game = game_;
    meta = meta_;
    kicker = Tr("Title ID %1")
                 .arg(QStringLiteral("%1").arg(game.program_id, 16, 16, QLatin1Char('0')))
                 .toUpper();
    cover = CoverUrl(game.icon);
    Reload();
    emit opened();
}

bool QuickGameBridge::Favorite() const {
    return UISettings::values.favorited_ids.contains(game.program_id);
}

bool QuickGameBridge::Running() const {
    return hooks.emulation_running && hooks.emulation_running();
}

void QuickGameBridge::Reload() {
    // The quick settings, as the game's own settings hold them.
    std::vector<QuickChoice> list = GameQuickChoices();
    std::vector<std::optional<u32>> current(list.size());
    bool mkw_recommended = true;
    if (hooks.with_game_settings && !Running()) {
        hooks.with_game_settings(game.program_id, [&] {
            for (size_t i = 0; i < list.size(); ++i) {
                current[i] = list[i].read();
            }
            mkw_recommended = Settings::values.mkw_recommended.GetValue();
            return false;
        });
    }
    recommended_offer = game.program_id == Settings::MarioKartWorldProgramId && !mkw_recommended;
    choices.clear();
    for (size_t i = 0; i < list.size(); ++i) {
        QStringList options{Tr("As in Settings")};
        int index = 0;
        for (size_t j = 0; j < list[i].items.size(); ++j) {
            options.append(list[i].items[j].first);
            if (current[i] && *current[i] == list[i].items[j].second) {
                index = static_cast<int>(j) + 1;
            }
        }
        QVariantMap entry;
        entry[QStringLiteral("label")] = list[i].label;
        entry[QStringLiteral("options")] = options;
        entry[QStringLiteral("current")] = index;
        choices.append(entry);
    }

    // The game's own options (owner 2026-12-06: at hand on its page too).
    options = option_source.read ? option_source.read(game.program_id) : QVariantList{};
    if (option_source.page_game) {
        option_source.page_game(game.program_id);
    }

    addons.clear();
    for (const QString& line : game.addons.split(QChar(10))) {
        if (!line.trimmed().isEmpty()) {
            addons.append(line.trimmed());
        }
    }

    // The game list's right-click entries, grouped as in its menu (Favorite and Start Game are
    // on the page itself).
    actions.clear();
    action_list.clear();
    if (menu != nullptr) {
        menu->deleteLater();
        menu = nullptr;
    }
    if (hooks.game_menu) {
        menu = new QMenu(window);
        hooks.game_menu(*menu, game.program_id, game.path.toStdString());
        QList<QAction*> entries = menu->actions();
        if (entries.size() > 4 && entries[1]->isSeparator() && entries[4]->isSeparator()) {
            entries.removeAt(2);
            entries.removeAt(0);
        }
        const auto add = [this](const QString& group, const QList<QAction*>& list_) {
            for (QAction* const action : list_) {
                if (action->isSeparator() || action->menu() != nullptr || !action->isVisible()) {
                    continue;
                }
                QVariantMap entry;
                entry[QStringLiteral("group")] = group;
                entry[QStringLiteral("text")] = action->text().remove(QLatin1Char('&'));
                entry[QStringLiteral("enabled")] = action->isEnabled();
                entry[QStringLiteral("index")] = static_cast<int>(action_list.size());
                actions.append(entry);
                action_list.emplace_back(action);
            }
        };
        add(Tr("Files"), entries);
        for (QAction* const entry : entries) {
            if (QMenu* const sub = entry->menu()) {
                add(sub->title().remove(QLatin1Char('&')), sub->actions());
            }
        }
    }
    emit changed();
}

void QuickGameBridge::goBack() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (back) {
            back();
        }
    });
}

void QuickGameBridge::play() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        hooks.play(game.path, game.program_id);
    });
}

void QuickGameBridge::playOnline() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (auto* const lobby = window->findChild<QAction*>(QStringLiteral("action_View_Lobby"))) {
            lobby->trigger();
        }
    });
}

void QuickGameBridge::toggleFavorite() {
    // The game list's own Favorite entry (the first of its menu) keeps its folder in step.
    if (!hooks.game_menu) {
        return;
    }
    QMenu temporary;
    hooks.game_menu(temporary, game.program_id, game.path.toStdString());
    if (!temporary.actions().isEmpty()) {
        temporary.actions().first()->trigger();
    }
    QTimer::singleShot(0, this, [this] { emit changed(); });
}

void QuickGameBridge::setChoice(int choice, int index) {
    std::vector<QuickChoice> list = GameQuickChoices();
    if (choice < 0 || choice >= static_cast<int>(list.size()) || Running() ||
        !hooks.with_game_settings) {
        return;
    }
    const auto& item = list[static_cast<size_t>(choice)];
    const std::optional<u32> value =
        index <= 0 || index > static_cast<int>(item.items.size())
            ? std::nullopt
            : std::optional<u32>{item.items[static_cast<size_t>(index - 1)].second};
    hooks.with_game_settings(game.program_id, [&] {
        item.write(value);
        return true;
    });
}

void QuickGameBridge::deleteShaderCache() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        hooks.delete_shader_cache(game.program_id);
    });
}

void QuickGameBridge::openAllSettings() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        // The Qt Quick Settings for this game when there are (Home sets the hook), else the classic
        // per-game dialog.
        if (hooks.open_game_settings_page) {
            hooks.open_game_settings_page(game.program_id);
            return;
        }
        hooks.game_settings(game.program_id, game.path.toStdString());
        Reload();
    });
}

void QuickGameBridge::manageSaves() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        ShowSavesWindow(window, hooks.emulation_running);
    });
}

void QuickGameBridge::SetOptionSource(OptionSource source) {
    option_source = std::move(source);
    emit changed();
}

void QuickGameBridge::setOption(int row, const QVariant& value) {
    if (!option_source.write || !option_source.read) {
        return;
    }
    option_source.write(game.program_id, row, value);
    options = option_source.read(game.program_id);
    emit changed();
}

void QuickGameBridge::runAction(int index) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (index < 0 || index >= static_cast<int>(action_list.size())) {
            return;
        }
        if (QAction* const action = action_list[static_cast<size_t>(index)].data()) {
            action->trigger();
        }
    });
}

} // namespace FritchiiUi
