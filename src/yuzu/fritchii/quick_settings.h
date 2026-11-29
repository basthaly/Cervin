// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include <QString>

#include "common/settings.h"

namespace FritchiiUi {

/// One quick setting of a game: its choices (none of them is "as in the main settings": that is
/// nullopt) and how it is read from and written to Settings::values while that game's settings are
/// loaded. The home screen and the game page show them.
struct QuickChoice {
    QString label;
    std::vector<std::pair<QString, u32>> items;
    std::function<std::optional<u32>()> read;          ///< nullopt: uses the main settings
    std::function<void(std::optional<u32>)> write;
};

template <typename T, bool ranged>
QuickChoice MakeChoice(const QString& label, std::vector<std::pair<QString, u32>> items,
                       Settings::SwitchableSetting<T, ranged>& setting) {
    return QuickChoice{
        .label = label,
        .items = std::move(items),
        .read = [&setting]() -> std::optional<u32> {
            if (setting.UsingGlobal()) {
                return std::nullopt;
            }
            return static_cast<u32>(setting.GetValue());
        },
        .write =
            [&setting](std::optional<u32> value) {
                if (!value) {
                    setting.SetGlobal(true);
                    return;
                }
                setting.SetGlobal(false);
                setting.SetValue(static_cast<T>(*value));
            },
    };
}

} // namespace FritchiiUi
