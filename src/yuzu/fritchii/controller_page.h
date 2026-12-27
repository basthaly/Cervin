// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>

#include <QWidget>

class ConfigureInputPlayer;
class InputProfiles;

namespace Core::HID {
class HIDCore;
}
namespace InputCommon {
class InputSubsystem;
}

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): one player's controls inside Cervin's Settings, in place of the
/// classic Settings window: the classic player page (devices, buttons, sticks, motion, profiles)
/// under a header with Back, the player's name and Connected, and Save / Cancel at the bottom.
class ControllerPage : public QWidget {
    Q_OBJECT

public:
    ControllerPage(QWidget* parent, int player, InputCommon::InputSubsystem* input_subsystem,
                   Core::HID::HIDCore& hid_core, bool powered_on, std::function<void()> save,
                   std::function<void()> close);
    ~ControllerPage() override;

private:
    void Save();

    int player;
    Core::HID::HIDCore& hid_core;
    bool saved = false;
    std::unique_ptr<InputProfiles> profiles;
    ConfigureInputPlayer* page = nullptr;
    std::function<void()> save;
    std::function<void()> close;
};

} // namespace FritchiiUi
