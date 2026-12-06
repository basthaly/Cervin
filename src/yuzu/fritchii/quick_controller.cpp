// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_controller.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QGroupBox>
#include <QPushButton>
#include <QQmlContext>
#include <QQuickWidget>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QUrl>

#include "common/logging.h"
#include "yuzu/configuration/configure_input_player.h"

namespace FritchiiUi {
namespace {

// The classic page's own words for an empty and a waiting button.
QString Classic(const char* text) {
    return QCoreApplication::translate("ConfigureInputPlayer", text);
}

QStringList Items(const QComboBox* combo) {
    QStringList list;
    if (combo != nullptr) {
        for (int i = 0; i < combo->count(); ++i) {
            list.append(combo->itemText(i));
        }
    }
    return list;
}

} // namespace

QuickControllerBridge::QuickControllerBridge(QObject* parent, ConfigureInputPlayer* engine_,
                                             int player_, Hooks hooks_)
    : QObject(parent), engine{engine_}, player{player_}, hooks{std::move(hooks_)} {
    // The buttons, by the classic page's names, in the order the page shows them.
    const auto spot = [this](const char* name, const QString& label = {}) -> int {
        auto* const button = engine->findChild<QPushButton*>(QString::fromLatin1(name));
        if (button == nullptr) {
            return -1;
        }
        QString text = label;
        if (text.isEmpty()) {
            if (auto* const box = qobject_cast<QGroupBox*>(button->parentWidget())) {
                text = box->title();
            }
        }
        spots.push_back({button, text.isEmpty() ? QString::fromLatin1(name) : text});
        return static_cast<int>(spots.size()) - 1;
    };
    const auto group = [this](const QString& title, std::initializer_list<int> ids) {
        std::vector<int> list;
        for (const int id : ids) {
            if (id >= 0) {
                list.push_back(id);
            }
        }
        groups.emplace_back(title, std::move(list));
    };
    group(tr("Left stick"), {spot("buttonLStickUp"), spot("buttonLStickDown"),
                             spot("buttonLStickLeft"), spot("buttonLStickRight"),
                             spot("buttonLStick", tr("Pressed")),
                             spot("buttonLStickMod", tr("Modifier"))});
    group(tr("Right stick"), {spot("buttonRStickUp"), spot("buttonRStickDown"),
                              spot("buttonRStickLeft"), spot("buttonRStickRight"),
                              spot("buttonRStick", tr("Pressed")),
                              spot("buttonRStickMod", tr("Modifier"))});
    group(tr("D-pad"), {spot("buttonDpadUp"), spot("buttonDpadDown"), spot("buttonDpadLeft"),
                        spot("buttonDpadRight")});
    group(tr("Buttons"), {spot("buttonA"), spot("buttonB"), spot("buttonX"), spot("buttonY"),
                          spot("buttonPlus"), spot("buttonMinus"), spot("buttonHome"),
                          spot("buttonScreenshot")});
    group(tr("Shoulders and triggers"),
          {spot("buttonL"), spot("buttonR"), spot("buttonZL"), spot("buttonZR"),
           spot("buttonSLLeft", tr("SL (left Joy-Con)")),
           spot("buttonSRLeft", tr("SR (left Joy-Con)")),
           spot("buttonSLRight", tr("SL (right Joy-Con)")),
           spot("buttonSRRight", tr("SR (right Joy-Con)"))});
    group(tr("Motion"), {spot("buttonMotionLeft"), spot("buttonMotionRight")});

    // The classic page changes its buttons' texts itself (mapping, defaults, profiles,
    // controller type): read them a few times a second while the page is open.
    timer = new QTimer(this);
    timer->setInterval(120);
    connect(timer, &QTimer::timeout, this, &QuickControllerBridge::Refresh);
    timer->start();
    Refresh();
}

QuickControllerBridge::~QuickControllerBridge() = default;

QQuickWidget* QuickControllerBridge::MakeView(QWidget* parent) {
    auto* const quick = new QQuickWidget(parent);
    quick->setResizeMode(QQuickWidget::SizeRootObjectToView);
    quick->setClearColor(QColor(0x0e, 0x0e, 0x10));
    quick->rootContext()->setContextProperty(QStringLiteral("controller"), this);
    quick->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/ControllerView.qml")));
    if (quick->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : quick->errors()) {
            LOG_ERROR(Frontend, "Controller page (Qt Quick): {}", error.toString().toStdString());
        }
        delete quick;
        return nullptr;
    }
    view = quick;
    return quick;
}

void QuickControllerBridge::SetPreview(QWidget* preview_) {
    preview = preview_;
}

void QuickControllerBridge::Refresh() {
    if (engine.isNull()) {
        return;
    }
    const QString not_set = Classic("[not set]");
    const QString waiting_text = Classic("[waiting]");
    bool waiting = false;

    QVariantList group_list;
    for (const auto& [title, ids] : groups) {
        QVariantList buttons;
        for (const int id : ids) {
            QPushButton* const button = spots[static_cast<size_t>(id)].button;
            if (!button->isVisibleTo(engine)) {
                continue;
            }
            const QString text = button->text();
            waiting = waiting || text == waiting_text;
            QVariantMap entry;
            entry[QStringLiteral("id")] = id;
            entry[QStringLiteral("label")] = spots[static_cast<size_t>(id)].label;
            entry[QStringLiteral("text")] = text == not_set ? QString{} : text;
            entry[QStringLiteral("waiting")] = text == waiting_text;
            entry[QStringLiteral("enabled")] = button->isEnabled();
            buttons.append(entry);
        }
        if (buttons.isEmpty()) {
            continue;
        }
        QVariantMap entry;
        entry[QStringLiteral("title")] = title;
        entry[QStringLiteral("buttons")] = buttons;
        // A stick's sliders.
        const int stick = title == tr("Left stick") ? 0 : title == tr("Right stick") ? 1 : -1;
        if (stick >= 0) {
            const QString side = stick == 0 ? QStringLiteral("L") : QStringLiteral("R");
            auto* const deadzone = engine->findChild<QSlider*>(QStringLiteral("slider%1StickDeadzone").arg(side));
            auto* const modifier = engine->findChild<QSlider*>(QStringLiteral("slider%1StickModifierRange").arg(side));
            auto* const range = engine->findChild<QSpinBox*>(QStringLiteral("spinbox%1StickRange").arg(side));
            auto* const range_box = engine->findChild<QGroupBox*>(QStringLiteral("button%1StickRangeGroup").arg(side));
            auto* const modifier_box = engine->findChild<QGroupBox*>(QStringLiteral("button%1StickModGroup").arg(side));
            entry[QStringLiteral("stick")] = stick;
            if (deadzone != nullptr && deadzone->isVisibleTo(engine)) {
                entry[QStringLiteral("deadzone")] = deadzone->value();
            }
            if (modifier != nullptr && modifier_box != nullptr && modifier_box->isVisibleTo(engine)) {
                entry[QStringLiteral("modifierScale")] = modifier->value();
            }
            if (range != nullptr && range_box != nullptr && range_box->isVisibleTo(engine)) {
                entry[QStringLiteral("range")] = range->value();
                entry[QStringLiteral("rangeMin")] = range->minimum();
                entry[QStringLiteral("rangeMax")] = range->maximum();
            }
        }
        group_list.append(entry);
    }

    QVariantMap next;
    next[QStringLiteral("groups")] = group_list;
    next[QStringLiteral("waiting")] = waiting;
    if (auto* const box = engine->findChild<QGroupBox*>(QStringLiteral("groupConnectedController"))) {
        next[QStringLiteral("connected")] = box->isChecked();
        next[QStringLiteral("connectable")] = box->isEnabled() && box->isCheckable();
    }
    if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboControllerType"))) {
        next[QStringLiteral("types")] = Items(combo);
        next[QStringLiteral("type")] = combo->currentIndex();
    }
    if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboDevices"))) {
        next[QStringLiteral("devices")] = Items(combo);
        next[QStringLiteral("device")] = combo->currentIndex();
    }
    if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboProfiles"))) {
        next[QStringLiteral("profiles")] = Items(combo);
        next[QStringLiteral("profile")] = combo->currentIndex();
    }
    if (auto* const box = engine->findChild<QGroupBox*>(QStringLiteral("mousePanningGroup"))) {
        next[QStringLiteral("mousePanning")] = box->isVisibleTo(engine);
    }
    if (next != state) {
        state = next;
        emit changed();
    }
}

void QuickControllerBridge::Later(std::function<void()> action) {
    QTimer::singleShot(0, this, [this, action = std::move(action)] {
        if (!engine.isNull()) {
            action();
        }
        Refresh();
    });
}

void QuickControllerBridge::map(int id) {
    if (id < 0 || id >= static_cast<int>(spots.size())) {
        return;
    }
    Later([this, id] {
        QPushButton* const button = spots[static_cast<size_t>(id)].button;
        if (button->isEnabled()) {
            button->click();
        }
    });
}

void QuickControllerBridge::menu(int id) {
    if (id < 0 || id >= static_cast<int>(spots.size())) {
        return;
    }
    // The classic button's own right-click menu, under the mouse.
    Later([this, id] {
        QPushButton* const button = spots[static_cast<size_t>(id)].button;
        emit button->customContextMenuRequested(button->mapFromGlobal(QCursor::pos()));
    });
}

void QuickControllerBridge::setConnected(bool connected) {
    Later([this, connected] {
        if (auto* const box = engine->findChild<QGroupBox*>(QStringLiteral("groupConnectedController"))) {
            box->setChecked(connected);
        }
    });
}

void QuickControllerBridge::setType(int index) {
    Later([this, index] {
        if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboControllerType"))) {
            combo->setCurrentIndex(index);
        }
    });
}

void QuickControllerBridge::refreshDevices() {
    Later([this] { engine->UpdateInputDeviceCombobox(); });
}

void QuickControllerBridge::setDevice(int index) {
    // The classic list maps the device's defaults when one is picked (activated, not a mere
    // index change).
    Later([this, index] {
        if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboDevices"))) {
            combo->setCurrentIndex(index);
            emit combo->activated(index);
        }
    });
}

void QuickControllerBridge::setProfile(int index) {
    Later([this, index] {
        if (auto* const combo = engine->findChild<QComboBox*>(QStringLiteral("comboProfiles"))) {
            combo->setCurrentIndex(index);
            emit combo->activated(index);
        }
    });
}

void QuickControllerBridge::newProfile() {
    Later([this] {
        if (auto* const button = engine->findChild<QPushButton*>(QStringLiteral("buttonProfilesNew"))) {
            button->click();
        }
    });
}

void QuickControllerBridge::saveProfile() {
    Later([this] {
        if (auto* const button = engine->findChild<QPushButton*>(QStringLiteral("buttonProfilesSave"))) {
            button->click();
        }
    });
}

void QuickControllerBridge::deleteProfile() {
    Later([this] {
        if (auto* const button = engine->findChild<QPushButton*>(QStringLiteral("buttonProfilesDelete"))) {
            button->click();
        }
    });
}

void QuickControllerBridge::setStickValue(int stick, int what, int value) {
    const QString side = stick == 0 ? QStringLiteral("L") : QStringLiteral("R");
    Later([this, side, what, value] {
        if (what == 0) {
            if (auto* const slider = engine->findChild<QSlider*>(QStringLiteral("slider%1StickDeadzone").arg(side))) {
                slider->setValue(value);
            }
        } else if (what == 1) {
            if (auto* const slider = engine->findChild<QSlider*>(QStringLiteral("slider%1StickModifierRange").arg(side))) {
                slider->setValue(value);
            }
        } else if (auto* const spin = engine->findChild<QSpinBox*>(QStringLiteral("spinbox%1StickRange").arg(side))) {
            spin->setValue(value);
        }
    });
}

void QuickControllerBridge::mousePanning() {
    Later([this] {
        if (auto* const button = engine->findChild<QPushButton*>(QStringLiteral("mousePanningButton"))) {
            button->click();
        }
    });
}

void QuickControllerBridge::defaults() {
    Later([this] { engine->RestoreDefaults(); });
}

void QuickControllerBridge::clearAll() {
    Later([this] { engine->ClearAll(); });
}

void QuickControllerBridge::save() {
    QTimer::singleShot(0, this, [this] {
        if (hooks.save) {
            hooks.save();
        }
    });
}

void QuickControllerBridge::cancel() {
    QTimer::singleShot(0, this, [this] {
        if (hooks.cancel) {
            hooks.cancel();
        }
    });
}

void QuickControllerBridge::setPreviewRect(qreal x, qreal y, qreal width, qreal height) {
    if (preview.isNull() || view.isNull()) {
        return;
    }
    if (width < 40 || height < 40) {
        preview->hide();
        return;
    }
    const QPoint origin = view->mapTo(preview->parentWidget(), QPoint(qRound(x), qRound(y)));
    preview->setGeometry(origin.x(), origin.y(), qRound(width), qRound(height));
    preview->show();
    preview->raise();
}

} // namespace FritchiiUi
