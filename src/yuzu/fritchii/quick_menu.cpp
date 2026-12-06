// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_menu.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QBuffer>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QQmlContext>
#include <QQuickWidget>
#include <QTimer>
#include <QUrl>

#include "common/logging.h"
#include "core/perf_stats.h"
#include "network/network.h"
#include "network/room_member.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/multiplayer_look.h"
#include "yuzu/main_window.h"

namespace FritchiiUi {
namespace {

constexpr Qt::WindowFlags MenuFlags =
    Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
constexpr std::size_t MaxSamples = 40;

/// The game's icon with round corners, as a data URL for the view.
QString IconUrl(const QPixmap& source) {
    constexpr int size = 88;
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), 22, 22);
        painter.setClipPath(clip);
        if (source.isNull()) {
            painter.fillRect(QRect(0, 0, size, size), QColor(0x24, 0x23, 0x2c));
        } else {
            painter.drawPixmap(QRect(0, 0, size, size), source);
        }
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    out.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
}

QString Shortcut(const QAction* action) {
    return action != nullptr ? action->shortcut().toString(QKeySequence::NativeText) : QString{};
}

QVariantMap Entry(const QString& id, const QString& icon, const QString& text,
                  const QString& hint = {}, const QString& kind = {}) {
    QVariantMap entry;
    entry[QStringLiteral("id")] = id;
    entry[QStringLiteral("icon")] = icon;
    entry[QStringLiteral("text")] = text;
    entry[QStringLiteral("hint")] = hint;
    entry[QStringLiteral("kind")] = kind;
    return entry;
}

} // namespace

QuickMenu::QuickMenu(MainWindow* main_window_, QuickMenuHooks hooks_)
    : QWidget(main_window_, MenuFlags), main_window{main_window_}, hooks{std::move(hooks_)} {
    setObjectName(QStringLiteral("CervinQuickMenu"));
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::StrongFocus);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    follow_timer = new QTimer(this);
    follow_timer->setInterval(200);
    connect(follow_timer, &QTimer::timeout, this, &QuickMenu::Follow);
    connect(main_window, &MainWindow::statsUpdated, this,
            [this](const Core::PerfStatsResults& results, const VideoCore::ShaderNotify&) {
                OnStats(results);
            });
    hide();
}

bool QuickMenu::Load() {
    if (view != nullptr) {
        return true;
    }
    if (load_failed) {
        return false;
    }
    view = new QQuickWidget(this);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(Qt::transparent);
    view->rootContext()->setContextProperty(QStringLiteral("menu"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/EscapeMenu.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Escape menu (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        view = nullptr;
        load_failed = true;
        return false;
    }
    layout()->addWidget(view);
    return true;
}

void QuickMenu::Rebuild() {
    const auto [name, icon] = hooks.game ? hooks.game() : std::pair<QString, QPixmap>{};
    game_name = name.isEmpty() ? tr("The game") : name;
    game_icon = IconUrl(icon);
    running = hooks.running && hooks.running();

    entries.clear();
    entries.append(Entry(QStringLiteral("back"), QStringLiteral("play"), tr("Back to the game"),
                         tr("Esc"), QStringLiteral("primary")));
    // The menu never pauses the game by itself (owner 2026-11-30: an online race would be lost):
    // Pause is an entry of its own.
    if (hooks.pause) {
        entries.append(Entry(QStringLiteral("pause"),
                             running ? QStringLiteral("pause") : QStringLiteral("play"),
                             running ? tr("Pause the game") : tr("Resume the game"),
                             Shortcut(hooks.pause)));
    }
    if (hooks.screenshot) {
        entries.append(Entry(QStringLiteral("screenshot"), QStringLiteral("camera"),
                             tr("Screenshot"), Shortcut(hooks.screenshot)));
    }
    QString room_text = tr("Multiplayer");
    if (auto member = Network::GetRoomMember().lock(); member && member->IsConnected()) {
        const auto info = member->GetRoomInformation();
        room_text = tr("Room: %1 · %n player(s)", "",
                       static_cast<int>(member->GetMemberInformation().size()))
                        .arg(QString::fromStdString(info.name));
    }
    entries.append(Entry(QStringLiteral("multiplayer"), QStringLiteral("globe"), room_text));
    // No "This game's settings": a game's settings can't change while it runs.
    if (hooks.settings) {
        entries.append(Entry(QStringLiteral("settings"), QStringLiteral("sliders"), tr("Settings")));
    }
    if (hooks.fullscreen) {
        const bool on = hooks.fullscreen->isChecked();
        entries.append(Entry(QStringLiteral("fullscreen"),
                             on ? QStringLiteral("shrink") : QStringLiteral("expand"),
                             on ? tr("Leave fullscreen") : tr("Fullscreen"),
                             Shortcut(hooks.fullscreen)));
    }
    if (hooks.performance) {
        const bool on = hooks.performance->isChecked();
        entries.append(Entry(QStringLiteral("performance"), QStringLiteral("chart"),
                             on ? tr("Hide the performance overlay")
                                : tr("Show the performance overlay")));
    }
    if (hooks.restart) {
        entries.append(
            Entry(QStringLiteral("restart"), QStringLiteral("restart"), tr("Restart the game")));
    }
    if (hooks.stop) {
        entries.append(Entry(QStringLiteral("stop"), QStringLiteral("leave"), tr("Quit the game"),
                             {}, QStringLiteral("danger")));
    }

    keys = tr("Esc to go back to the game") +
           (hooks.fullscreen && !Shortcut(hooks.fullscreen).isEmpty()
                ? QStringLiteral("   ·   ") + tr("%1 fullscreen").arg(Shortcut(hooks.fullscreen))
                : QString{});
    emit changed();
    emit perfChanged();
}

void QuickMenu::activate(const QString& id) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        // Each entry but Pause and Fullscreen closes the menu first, then does its part.
        const auto then = [this](QAction* action) {
            Continue();
            if (action != nullptr) {
                action->trigger();
            }
        };
        if (id == QStringLiteral("back")) {
            Continue();
        } else if (id == QStringLiteral("pause") && hooks.pause) {
            hooks.pause->trigger();
            // The menu stays: its entry and the state under the name follow.
            QTimer::singleShot(150, this, &QuickMenu::Rebuild);
        } else if (id == QStringLiteral("screenshot")) {
            then(hooks.screenshot);
        } else if (id == QStringLiteral("multiplayer")) {
            // The room (or the rooms when in none) beside the menu, in the space right of it
            // (owner 2026-12-06); the menu stays, and the page's Back comes back to it.
            slot_open = true;
            SetPageSlot(Slot(), [this] {
                QTimer::singleShot(150, this, [this] {
                    if (!isVisible() || PageInSlot()) {
                        return; // another page took its place (the room after the rooms)
                    }
                    Rebuild();
                    activateWindow();
                    if (view != nullptr) {
                        view->setFocus();
                    }
                });
            });
            OpenMultiplayer(main_window);
        } else if (id == QStringLiteral("settings")) {
            then(hooks.settings);
        } else if (id == QStringLiteral("fullscreen") && hooks.fullscreen) {
            hooks.fullscreen->trigger();
            QTimer::singleShot(300, this, [this] {
                Follow();
                Rebuild();
            });
        } else if (id == QStringLiteral("performance")) {
            then(hooks.performance);
        } else if (id == QStringLiteral("restart")) {
            then(hooks.restart);
        } else if (id == QStringLiteral("stop")) {
            then(hooks.stop);
        }
    });
}

void QuickMenu::resume() {
    Continue();
}

void QuickMenu::Toggle() {
    if (isVisible()) {
        Continue();
    } else {
        Open();
    }
}

void QuickMenu::Open() {
    QWidget* const render = hooks.render ? hooks.render() : nullptr;
    if (render == nullptr || !render->isVisible() || !Load()) {
        return;
    }
    Rebuild();
    Follow();
    show();
    raise();
    activateWindow();
    view->setFocus();
    follow_timer->start();
}

QRect QuickMenu::Slot() const {
    // Right of the menu's panel (x 24, width 380 in EscapeMenu.qml), with the same margins.
    constexpr int left = 24 + 380 + 24;
    constexpr int margin = 24;
    const QRect area = geometry();
    return QRect(area.left() + left, area.top() + margin,
                 (std::max)(420, area.width() - left - margin),
                 (std::max)(200, area.height() - 2 * margin));
}

void QuickMenu::CloseSlot() {
    if (slot_open) {
        slot_open = false;
        SetPageSlot({});
    }
}

void QuickMenu::Continue() {
    CloseSlot();
    follow_timer->stop();
    hide();
    if (QWidget* const render = hooks.render ? hooks.render() : nullptr) {
        render->activateWindow();
        render->setFocus();
    }
}

void QuickMenu::Dismiss() {
    CloseSlot();
    follow_timer->stop();
    hide();
}

void QuickMenu::SavePreview(const QRect& area, const QString& file) {
    if (!Load()) {
        return;
    }
    samples = {58, 60, 60, 59, 60, 60, 61, 60, 42, 60, 60, 59, 60, 60, 60, 60};
    last_fps = 60;
    last_frametime_ms = 16.6;
    last_speed = 100;
    Rebuild();
    setGeometry(area);
    show();
    QTimer::singleShot(800, this, [this, file] {
        grab().save(file);
        Dismiss();
    });
}

void QuickMenu::Follow() {
    QWidget* const render = hooks.render ? hooks.render() : nullptr;
    if (render == nullptr || !render->isVisible()) {
        Dismiss();
        return;
    }
    if (parentWidget() != render->window()) {
        setParent(render->window(), MenuFlags);
    }
    const QRect area(render->mapToGlobal(QPoint(0, 0)), render->size());
    if (geometry() != area) {
        setGeometry(area);
        if (slot_open) {
            SetPageSlot(Slot());
        }
    }
}

void QuickMenu::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    // A click on the menu brings its window to the front, over the room beside it.
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && slot_open) {
        QTimer::singleShot(0, this, [] { RaiseSlotPages(); });
    }
}

void QuickMenu::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        Continue();
        return;
    }
    QWidget::keyPressEvent(event);
}

void QuickMenu::OnStats(const Core::PerfStatsResults& results) {
    // Only while the game runs: paused, the card keeps how it ran.
    if (!hooks.running || !hooks.running()) {
        return;
    }
    if (!std::isnan(results.average_game_fps) && results.average_game_fps > 0.5) {
        last_fps = results.average_game_fps;
        samples.push_back(last_fps);
        while (samples.size() > MaxSamples) {
            samples.pop_front();
        }
    }
    if (!std::isnan(results.frametime)) {
        last_frametime_ms = results.frametime * 1000.0;
    }
    if (!std::isnan(results.emulation_speed)) {
        last_speed = results.emulation_speed * 100.0;
    }
    if (isVisible()) {
        emit perfChanged();
    }
}

int QuickMenu::Fps() const {
    return static_cast<int>(std::lround(last_fps));
}

bool QuickMenu::Steady() const {
    double low = last_fps;
    for (const double sample : samples) {
        low = (std::min)(low, sample);
    }
    return low >= last_fps * 0.9;
}

QString QuickMenu::FrameTime() const {
    return tr("%1 ms").arg(last_frametime_ms, 0, 'f', 1);
}

QString QuickMenu::Speed() const {
    return tr("%1 %").arg(std::lround(last_speed));
}

QVariantList QuickMenu::Samples() const {
    QVariantList list;
    for (const double sample : samples) {
        list.append(sample);
    }
    return list;
}

void QuickMenu::ShowHint() {
    QWidget* const render = hooks.render ? hooks.render() : nullptr;
    if (render == nullptr || !render->isVisible() || isVisible()) {
        return;
    }
    if (hint == nullptr) {
        hint = new QWidget(render->window(), MenuFlags | Qt::WindowDoesNotAcceptFocus);
        hint->setAttribute(Qt::WA_TranslucentBackground);
        hint->setAttribute(Qt::WA_ShowWithoutActivating);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto* layout = new QHBoxLayout(hint);
        layout->setContentsMargins(0, 0, 0, 0);
        // Cervin 2026-11-30: in Qt Quick (qml/EscapeHint.qml); the label if it can't load.
        auto* view = new QQuickWidget(hint);
        view->setResizeMode(QQuickWidget::SizeViewToRootObject);
        view->setClearColor(Qt::transparent);
        view->setAttribute(Qt::WA_TransparentForMouseEvents);
        view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/EscapeHint.qml")));
        if (view->status() == QQuickWidget::Ready) {
            layout->addWidget(view);
        } else {
            delete view;
            auto* label = new QLabel(hint);
            label->setObjectName(QStringLiteral("CervinEscapeHint"));
            label->setText(tr("<b>Esc</b>  menu: pause, screenshot, multiplayer, quit"));
            layout->addWidget(label);
        }
    }
    if (hint->parentWidget() != render->window()) {
        hint->setParent(render->window(), MenuFlags | Qt::WindowDoesNotAcceptFocus);
    }
    hint->adjustSize();
    const QRect area(render->mapToGlobal(QPoint(0, 0)), render->size());
    hint->move(area.center().x() - hint->width() / 2, area.bottom() - hint->height() - 40);
    hint->show();
    hint->raise();
    QTimer::singleShot(5000, hint, [this] { hint->hide(); });
}

} // namespace FritchiiUi
