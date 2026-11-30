// SPDX-License-Identifier: GPL-3.0-or-later

// Cervin (owner 2026-11-30): the Qt Quick Settings pages that were classic until then: the
// players (Controls), the game folders and data folders (Folders and games), the language list
// (Interface), the network interfaces (Network) and the shortcuts.

#include <algorithm>

#include <QTimer>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QKeySequence>
#include <QLocale>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/param_package.h"
#include "common/settings.h"
#include "core/internal_network/network_interface.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/quick_settings_page.h"
#include "yuzu/hotkeys.h"

namespace FritchiiUi {
namespace {

enum CategoryId {
    Graphics, Games, Audio, System, General, Controls, Network, Folders, Interface, Shortcuts
};

/// The data folders the Folders page lists, in its order.
constexpr Common::FS::EdenPath DataPaths[] = {
    Common::FS::EdenPath::NANDDir,   Common::FS::EdenPath::SDMCDir,
    Common::FS::EdenPath::LoadDir,   Common::FS::EdenPath::DumpDir,
    Common::FS::EdenPath::ScreenshotsDir,
};

QString DataPathName(Common::FS::EdenPath path) {
    switch (path) {
    case Common::FS::EdenPath::NANDDir:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge",
                                           "Console memory (NAND)");
    case Common::FS::EdenPath::SDMCDir:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "SD card");
    case Common::FS::EdenPath::LoadDir:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Mods and cheats");
    case Common::FS::EdenPath::DumpDir:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Dumps");
    case Common::FS::EdenPath::ScreenshotsDir:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Screenshots");
    default:
        return {};
    }
}

QString ControllerName(Settings::ControllerType type) {
    switch (type) {
    case Settings::ControllerType::ProController:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Pro Controller");
    case Settings::ControllerType::DualJoyconDetached:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Two Joy-Con");
    case Settings::ControllerType::LeftJoycon:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Left Joy-Con");
    case Settings::ControllerType::RightJoycon:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Right Joy-Con");
    case Settings::ControllerType::Handheld:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Handheld");
    case Settings::ControllerType::GameCube:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "GameCube controller");
    default:
        return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Other controller");
    }
}

/// What a player's buttons come from: the keyboard, a controller, or nothing yet.
QString DeviceName(const Settings::PlayerInput& player) {
    for (const std::string& button : player.buttons) {
        if (button.empty()) {
            continue;
        }
        const Common::ParamPackage params(button);
        const std::string engine = params.Get("engine", "");
        if (engine == "keyboard") {
            return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Keyboard");
        }
        if (!engine.empty()) {
            return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Controller");
        }
    }
    return QCoreApplication::translate("FritchiiUi::QuickSettingsBridge", "Not set");
}

QString HotkeyName(const std::string& action) {
    // The stored name is kept for old configurations (see configure_hotkeys.cpp).
    if (action == "Exit Eglantine") {
        return QCoreApplication::translate("Hotkeys", "Exit Cervin");
    }
    return QCoreApplication::translate("Hotkeys", action.c_str());
}

} // namespace

std::pair<QStringList, QStringList> QuickSettingsBridge::Choices(
    const Settings::BasicSetting* setting) const {
    QStringList values;
    QStringList texts;
    if (setting == &Settings::values.network_interface) {
        for (const auto& iface : Network::GetAvailableNetworkInterfaces()) {
            values.append(QString::fromStdString(iface.name));
            texts.append(QString::fromStdString(iface.name));
        }
        const QString current = QString::fromStdString(Settings::values.network_interface.GetValue());
        if (!current.isEmpty() && !values.contains(current)) {
            values.prepend(current);
            texts.prepend(current);
        }
    } else if (setting == &UISettings::values.language) {
        values.append(QString{});
        texts.append(tr("System language"));
        values.append(QStringLiteral("en"));
        texts.append(QStringLiteral("English"));
        for (const QString& file :
             QDir(QStringLiteral(":/languages/")).entryList({QStringLiteral("*.qm")}, QDir::Files)) {
            const QString locale = file.chopped(3);
            if (values.contains(locale)) {
                continue;
            }
            QString name = QLocale(locale).nativeLanguageName();
            if (!name.isEmpty()) {
                name[0] = name[0].toUpper();
            }
            values.append(locale);
            texts.append(name.isEmpty() ? locale : name);
        }
    }
    return {values, texts};
}

void QuickSettingsBridge::BuildExtra() {
    extra.clear();
    if (!search.trimmed().isEmpty()) {
        return;
    }
    if (category == Controls) {
        QVariantList players;
        const auto& list = Settings::values.players.GetValue();
        for (size_t i = 0; i < 8 && i < list.size(); ++i) {
            const Settings::PlayerInput& player = list[i];
            QVariantMap item;
            item[QStringLiteral("index")] = static_cast<int>(i);
            item[QStringLiteral("name")] = tr("Player %1").arg(i + 1);
            item[QStringLiteral("connected")] = player.connected;
            item[QStringLiteral("type")] = ControllerName(player.controller_type);
            item[QStringLiteral("device")] = DeviceName(player);
            players.append(item);
        }
        extra[QStringLiteral("players")] = players;
    } else if (category == Folders) {
        QVariantList folders;
        const auto& dirs = UISettings::values.game_dirs;
        for (qsizetype i = 0; i < dirs.size(); ++i) {
            const std::string& path = dirs[i].path;
            if (path == "SDMC" || path == "UserNAND" || path == "SysNAND") {
                continue; // the console's own places, always scanned
            }
            QVariantMap item;
            item[QStringLiteral("index")] = static_cast<int>(i);
            item[QStringLiteral("path")] = QDir::toNativeSeparators(QString::fromStdString(path));
            item[QStringLiteral("deep")] = dirs[i].deep_scan;
            folders.append(item);
        }
        extra[QStringLiteral("folders")] = folders;
        QVariantList paths;
        for (int id = 0; id < static_cast<int>(std::size(DataPaths)); ++id) {
            QVariantMap item;
            item[QStringLiteral("id")] = id;
            item[QStringLiteral("name")] = DataPathName(DataPaths[id]);
            item[QStringLiteral("path")] = QDir::toNativeSeparators(
                QString::fromStdString(Common::FS::GetEdenPathString(DataPaths[id])));
            paths.append(item);
        }
        extra[QStringLiteral("paths")] = paths;
    } else if (category == Shortcuts && hooks.hotkeys != nullptr) {
        shortcut_ids.clear();
        QVariantList groups;
        for (const auto& [group, actions] : hooks.hotkeys->hotkey_groups) {
            QVariantList items;
            for (const auto& [action, hotkey] : actions) {
                QVariantMap item;
                item[QStringLiteral("id")] = static_cast<int>(shortcut_ids.size());
                item[QStringLiteral("name")] = HotkeyName(action);
                item[QStringLiteral("keys")] = hotkey.keyseq.toString(QKeySequence::NativeText);
                item[QStringLiteral("controller")] =
                    QString::fromStdString(hotkey.controller_keyseq);
                shortcut_ids.emplace_back(group, action);
                items.append(item);
            }
            QVariantMap entry;
            entry[QStringLiteral("name")] =
                QCoreApplication::translate("Hotkeys", group.c_str());
            entry[QStringLiteral("items")] = items;
            groups.append(entry);
        }
        extra[QStringLiteral("shortcuts")] = groups;
        extra[QStringLiteral("conflict")] = shortcut_conflict;
    }
}

void QuickSettingsBridge::configurePlayer(int player) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.open_controls) {
            hooks.open_controls(player);
            Rebuild();
        }
    });
}

void QuickSettingsBridge::addFolder() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.add_folder) {
            hooks.add_folder();
            Rebuild();
        }
    });
}

void QuickSettingsBridge::removeFolder(int index) {
    auto& dirs = UISettings::values.game_dirs;
    if (index < 0 || index >= dirs.size()) {
        return;
    }
    LOG_INFO(Frontend, "Settings: game folder removed");
    dirs.removeAt(index);
    if (hooks.games_changed) {
        hooks.games_changed();
    }
    Rebuild();
}

void QuickSettingsBridge::setDeepScan(int index, bool deep) {
    auto& dirs = UISettings::values.game_dirs;
    if (index < 0 || index >= dirs.size()) {
        return;
    }
    dirs[index].deep_scan = deep;
    if (hooks.games_changed) {
        hooks.games_changed();
    }
    Rebuild();
}

void QuickSettingsBridge::browsePath(int id) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (id < 0 || id >= static_cast<int>(std::size(DataPaths)) || Running()) {
            return;
        }
        const Common::FS::EdenPath which = DataPaths[id];
        const QString current = QString::fromStdString(Common::FS::GetEdenPathString(which));
        const QString chosen = QFileDialog::getExistingDirectory(nullptr, DataPathName(which), current);
        if (chosen.isEmpty()) {
            return;
        }
        Common::FS::SetEdenPath(which, chosen.toStdString());
        LOG_INFO(Frontend, "Settings: data folder {} changed", id);
        if (hooks.save) {
            hooks.save();
        }
        Rebuild();
    });
}

void QuickSettingsBridge::setShortcut(int id, int key, int modifiers) {
    if (id < 0 || id >= static_cast<int>(shortcut_ids.size()) || hooks.hotkeys == nullptr) {
        return;
    }
    // A modifier alone is not a shortcut yet: wait for the key.
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt ||
        key == Qt::Key_Meta || key == 0 || key == Qt::Key_unknown) {
        return;
    }
    const QKeySequence sequence{
        QKeyCombination{static_cast<Qt::KeyboardModifiers>(modifiers), static_cast<Qt::Key>(key)}};
    const auto& [group, action] = shortcut_ids[static_cast<size_t>(id)];
    for (const auto& [other_group, actions] : hooks.hotkeys->hotkey_groups) {
        for (const auto& [other_action, hotkey] : actions) {
            if ((other_group != group || other_action != action) && hotkey.keyseq == sequence) {
                shortcut_conflict = tr("%1 is already used by \"%2\".")
                                        .arg(sequence.toString(QKeySequence::NativeText),
                                             HotkeyName(other_action));
                Rebuild();
                return;
            }
        }
    }
    shortcut_conflict.clear();
    hooks.hotkeys->hotkey_groups[group][action].keyseq = sequence;
    if (hooks.hotkeys_changed) {
        hooks.hotkeys_changed();
    }
    Rebuild();
}

void QuickSettingsBridge::clearShortcut(int id) {
    if (id < 0 || id >= static_cast<int>(shortcut_ids.size()) || hooks.hotkeys == nullptr) {
        return;
    }
    const auto& [group, action] = shortcut_ids[static_cast<size_t>(id)];
    hooks.hotkeys->hotkey_groups[group][action].keyseq = QKeySequence();
    shortcut_conflict.clear();
    if (hooks.hotkeys_changed) {
        hooks.hotkeys_changed();
    }
    Rebuild();
}

void QuickSettingsBridge::resetShortcut(int id) {
    if (id < 0 || id >= static_cast<int>(shortcut_ids.size()) || hooks.hotkeys == nullptr) {
        return;
    }
    const auto& [group, action] = shortcut_ids[static_cast<size_t>(id)];
    for (const UISettings::Shortcut& shortcut : UISettings::default_hotkeys) {
        if (shortcut.group == group && shortcut.name == action) {
            hooks.hotkeys->hotkey_groups[group][action].keyseq = QKeySequence::fromString(
                QString::fromStdString(shortcut.shortcut.keyseq), QKeySequence::NativeText);
            hooks.hotkeys->hotkey_groups[group][action].controller_keyseq =
                shortcut.shortcut.controller_keyseq;
        }
    }
    shortcut_conflict.clear();
    if (hooks.hotkeys_changed) {
        hooks.hotkeys_changed();
    }
    Rebuild();
}

} // namespace FritchiiUi
