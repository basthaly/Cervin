// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_menu.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QTimer>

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

/// The last frame rates as small bars; a slow one in amber.
class FpsBars final : public QWidget {
public:
    FpsBars(QWidget* parent, const std::deque<double>* samples_)
        : QWidget(parent), samples{samples_} {
        setFixedHeight(44);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (samples->empty()) {
            return;
        }
        const double top = std::max(60.0, *std::max_element(samples->begin(), samples->end()));
        const double gap = 3.0;
        const double width = (static_cast<double>(this->width()) - gap * (MaxSamples - 1)) /
                             static_cast<double>(MaxSamples);
        double x = this->width() - width;
        for (auto it = samples->rbegin(); it != samples->rend(); ++it) {
            const double h = std::max(2.0, *it / top * height());
            painter.setPen(Qt::NoPen);
            painter.setBrush(*it < 50.0 ? QColor(0xfc, 0xd3, 0x4d) : QColor(0x4b, 0x4b, 0x57));
            painter.drawRoundedRect(QRectF(x, height() - h, width, h), 2, 2);
            x -= width + gap;
        }
    }

private:
    const std::deque<double>* samples;
};

QPixmap RoundedIcon(const QPixmap& source, int size) {
    const qreal ratio = qApp->devicePixelRatio();
    QPixmap out(QSize(size, size) * ratio);
    out.setDevicePixelRatio(ratio);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), 12, 12);
    painter.setClipPath(clip);
    if (source.isNull()) {
        painter.fillRect(QRect(0, 0, size, size), QColor(0x24, 0x23, 0x2c));
    } else {
        painter.drawPixmap(QRect(0, 0, size, size), source);
    }
    return out;
}

QString Shortcut(const QAction* action) {
    return action != nullptr ? action->shortcut().toString(QKeySequence::NativeText) : QString{};
}

} // namespace

QuickMenu::QuickMenu(MainWindow* main_window_, QuickMenuHooks hooks_)
    : QWidget(main_window_, MenuFlags), main_window{main_window_}, hooks{std::move(hooks_)} {
    setObjectName(QStringLiteral("CervinQuickMenu"));
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::StrongFocus);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(24, 24, 24, 24);
    row->setSpacing(24);

    panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("CervinQuickMenuPanel"));
    panel->setFixedWidth(380);
    auto* column = new QVBoxLayout(panel);
    column->setContentsMargins(16, 20, 16, 16);
    column->setSpacing(6);
    auto* head = new QHBoxLayout;
    head->setContentsMargins(8, 0, 8, 12);
    head->setSpacing(12);
    game_icon = new QLabel(panel);
    game_icon->setFixedSize(44, 44);
    auto* names = new QVBoxLayout;
    names->setSpacing(2);
    game_name = new QLabel(panel);
    game_name->setObjectName(QStringLiteral("CervinQuickMenuGame"));
    game_state = new QLabel(panel);
    game_state->setObjectName(QStringLiteral("CervinQuickMenuState"));
    names->addWidget(game_name);
    names->addWidget(game_state);
    head->addWidget(game_icon);
    head->addLayout(names, 1);
    column->addLayout(head);
    items = new QVBoxLayout;
    items->setSpacing(4);
    column->addLayout(items, 1);
    row->addWidget(panel);

    row->addStretch(1);

    auto* right = new QVBoxLayout;
    right->setSpacing(0);
    perf = new QFrame(this);
    perf->setObjectName(QStringLiteral("CervinPerfCard"));
    perf->setFixedWidth(300);
    auto* perf_column = new QVBoxLayout(perf);
    perf_column->setContentsMargins(18, 16, 18, 18);
    perf_column->setSpacing(12);
    auto* fps_row = new QHBoxLayout;
    fps_label = new QLabel(perf);
    fps_label->setObjectName(QStringLiteral("CervinPerfFps"));
    auto* fps_unit = new QLabel(tr("frames/s"), perf);
    fps_unit->setObjectName(QStringLiteral("CervinPerfUnit"));
    fps_state = new QLabel(perf);
    fps_state->setObjectName(QStringLiteral("CervinPerfState"));
    fps_row->addWidget(fps_label, 0, Qt::AlignBaseline);
    fps_row->addWidget(fps_unit, 0, Qt::AlignBaseline);
    fps_row->addStretch(1);
    fps_row->addWidget(fps_state, 0, Qt::AlignBaseline);
    perf_column->addLayout(fps_row);
    bars = new FpsBars(perf, &samples);
    perf_column->addWidget(bars);
    auto* numbers = new QHBoxLayout;
    numbers->setSpacing(16);
    const auto number = [&](const QString& caption, QLabel*& value) {
        auto* box = new QVBoxLayout;
        box->setSpacing(2);
        auto* label = new QLabel(caption, perf);
        label->setObjectName(QStringLiteral("CervinPerfCaption"));
        value = new QLabel(perf);
        value->setObjectName(QStringLiteral("CervinPerfValue"));
        box->addWidget(label);
        box->addWidget(value);
        numbers->addLayout(box, 1);
    };
    number(tr("Frame"), frame_label);
    number(tr("Speed"), speed_label);
    perf_column->addLayout(numbers);
    right->addWidget(perf);
    right->addStretch(1);
    keys = new QLabel(this);
    keys->setObjectName(QStringLiteral("CervinQuickMenuKeys"));
    right->addWidget(keys, 0, Qt::AlignRight);
    row->addLayout(right);

    follow_timer = new QTimer(this);
    follow_timer->setInterval(200);
    connect(follow_timer, &QTimer::timeout, this, &QuickMenu::Follow);
    connect(main_window, &MainWindow::statsUpdated, this,
            [this](const Core::PerfStatsResults& results, const VideoCore::ShaderNotify&) {
                OnStats(results);
            });
    hide();
}

QPushButton* QuickMenu::Item(const QString& icon, const QString& text, const QString& hint) {
    auto* button = new QPushButton(panel);
    button->setObjectName(QStringLiteral("CervinMenuItem"));
    button->setCursor(Qt::PointingHandCursor);
    auto* layout = new QHBoxLayout(button);
    layout->setContentsMargins(10, 0, 14, 0);
    layout->setSpacing(14);
    auto* badge = new QLabel(button);
    badge->setObjectName(QStringLiteral("CervinMenuIcon"));
    badge->setFixedSize(34, 34);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(Glyph(icon, 0xececf1, 17).pixmap(17));
    badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* label = new QLabel(text, button);
    label->setObjectName(QStringLiteral("CervinMenuText"));
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(badge);
    layout->addWidget(label, 1);
    if (!hint.isEmpty()) {
        auto* side = new QLabel(hint, button);
        side->setObjectName(QStringLiteral("CervinMenuHint"));
        side->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(side);
    }
    button->setMinimumHeight(52);
    items->addWidget(button);
    return button;
}

void QuickMenu::Rebuild() {
    while (QLayoutItem* item = items->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }
    const auto [name, icon] = hooks.game ? hooks.game() : std::pair<QString, QPixmap>{};
    game_icon->setPixmap(RoundedIcon(icon, 44));
    game_name->setText(name.isEmpty() ? tr("The game") : name);
    const bool running = hooks.running && hooks.running();
    game_state->setText(running ? tr("Running") : tr("Paused"));

    // Each entry closes the menu first. The menu never pauses the game by itself (owner
    // 2026-11-30: an online race would be lost): Pause is an entry of its own.
    const auto then = [this](QAction* action, bool) {
        return [this, action] {
            Continue();
            if (action != nullptr) {
                action->trigger();
            }
        };
    };

    QPushButton* back = Item(QStringLiteral("play"), tr("Back to the game"), tr("Esc"));
    back->setProperty("cervinPrimary", true);
    connect(back, &QPushButton::clicked, this, &QuickMenu::Continue);

    if (hooks.pause) {
        QPushButton* pause = Item(running ? QStringLiteral("pause") : QStringLiteral("play"),
                                  running ? tr("Pause the game") : tr("Resume the game"),
                                  Shortcut(hooks.pause));
        connect(pause, &QPushButton::clicked, this, [this] {
            hooks.pause->trigger();
            // The menu stays: its entry and the state under the name follow.
            QTimer::singleShot(150, this, &QuickMenu::Rebuild);
        });
    }

    if (hooks.screenshot) {
        connect(Item(QStringLiteral("capture"), tr("Screenshot"), Shortcut(hooks.screenshot)),
                &QPushButton::clicked, this, then(hooks.screenshot, true));
    }

    QString room_text = tr("Multiplayer");
    if (auto member = Network::GetRoomMember().lock(); member && member->IsConnected()) {
        const auto info = member->GetRoomInformation();
        room_text = tr("Room: %1 · %n player(s)", "",
                       static_cast<int>(member->GetMemberInformation().size()))
                        .arg(QString::fromStdString(info.name));
    }
    connect(Item(QStringLiteral("network"), room_text, {}), &QPushButton::clicked, this, [this] {
        Continue();
        OpenMultiplayer(main_window);
    });

    // No "This game's settings": a game's settings can't change while it runs.
    if (hooks.settings) {
        connect(Item(QStringLiteral("settings"), tr("Settings"), {}), &QPushButton::clicked, this,
                then(hooks.settings, false));
    }
    if (hooks.fullscreen) {
        const bool on = hooks.fullscreen->isChecked();
        QPushButton* full =
            Item(on ? QStringLiteral("fullscreen-exit") : QStringLiteral("fullscreen"),
                 on ? tr("Leave fullscreen") : tr("Fullscreen"), Shortcut(hooks.fullscreen));
        connect(full, &QPushButton::clicked, this, [this] {
            hooks.fullscreen->trigger();
            QTimer::singleShot(300, this, [this] {
                Follow();
                Rebuild();
            });
        });
    }
    if (hooks.performance) {
        const bool on = hooks.performance->isChecked();
        connect(Item(QStringLiteral("list"),
                     on ? tr("Hide the performance overlay") : tr("Show the performance overlay"),
                     {}),
                &QPushButton::clicked, this, then(hooks.performance, true));
    }
    if (hooks.restart) {
        connect(Item(QStringLiteral("restart"), tr("Restart the game"), {}), &QPushButton::clicked,
                this, then(hooks.restart, false));
    }
    items->addStretch(1);
    if (hooks.stop) {
        QPushButton* quit = Item(QStringLiteral("leave"), tr("Quit the game"), {});
        quit->setProperty("cervinDanger", true);
        connect(quit, &QPushButton::clicked, this, then(hooks.stop, false));
    }

    keys->setText(tr("Esc to go back to the game") +
                  (hooks.fullscreen && !Shortcut(hooks.fullscreen).isEmpty()
                       ? QStringLiteral("   ·   ") +
                             tr("%1 fullscreen").arg(Shortcut(hooks.fullscreen))
                       : QString{}));
    UpdatePerf();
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
    if (render == nullptr || !render->isVisible()) {
        return;
    }
    Rebuild();
    Follow();
    show();
    raise();
    activateWindow();
    setFocus();
    follow_timer->start();
}

void QuickMenu::Continue() {
    follow_timer->stop();
    hide();
    if (QWidget* const render = hooks.render ? hooks.render() : nullptr) {
        render->activateWindow();
        render->setFocus();
    }
}

void QuickMenu::Dismiss() {
    follow_timer->stop();
    hide();
    resume_on_close = false;
}

void QuickMenu::SavePreview(const QRect& area, const QString& file) {
    samples = {58, 60, 60, 59, 60, 60, 61, 60, 42, 60, 60, 59, 60, 60, 60, 60};
    last_fps = 60;
    last_frametime_ms = 16.6;
    last_speed = 100;
    resume_on_close = true;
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
    }
}

void QuickMenu::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(8, 8, 10, 150));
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
        UpdatePerf();
    }
}

void QuickMenu::UpdatePerf() {
    perf->setVisible(!samples.empty());
    fps_label->setText(QString::number(std::lround(last_fps)));
    double low = last_fps;
    for (const double sample : samples) {
        low = std::min(low, sample);
    }
    const bool steady = low >= last_fps * 0.9;
    fps_state->setText(steady ? tr("Steady") : tr("Uneven"));
    fps_state->setProperty("cervinUneven", !steady);
    fps_state->style()->unpolish(fps_state);
    fps_state->style()->polish(fps_state);
    frame_label->setText(tr("%1 ms").arg(last_frametime_ms, 0, 'f', 1));
    speed_label->setText(tr("%1 %").arg(std::lround(last_speed)));
    bars->update();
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
        auto* label = new QLabel(hint);
        label->setObjectName(QStringLiteral("CervinEscapeHint"));
        label->setText(tr("<b>Esc</b>  menu: pause, screenshot, multiplayer, quit"));
        layout->addWidget(label);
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
