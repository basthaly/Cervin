// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>
#include <utility>
#include <vector>

#include <QString>

#include "yuzu/configuration/setting_cards.h"

namespace FritchiiUi {

/// What a setting's details panel says on top of setting_guide.cpp: the card texts a setting
/// lacks there, and what each of its choices does (owner 2026-12-06: "je regarde la VSync et je
/// n'ai aucune idée de ce que cela change"). Every text is already translated.
struct SettingDetails {
    QString what;
    QString effect;
    std::vector<ConfigurationShared::GuideChip> chips;
    QString reco;
    /// The value as saved (an enum's number, "true" or "false") and what that choice does.
    std::vector<std::pair<std::string_view, QString>> choices;
};

/// The details for a setting (its config name, e.g. "use_vsync"). False when there are none.
bool FindDetails(std::string_view key, SettingDetails& details);

} // namespace FritchiiUi
