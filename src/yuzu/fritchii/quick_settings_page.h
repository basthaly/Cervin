// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QObject>
#include <QVariant>

#include "common/common_types.h"
#include "qt_common/config/shared_translation.h"

class HotkeyRegistry;
class QQuickWidget;
class QWidget;

namespace Settings {
class BasicSetting;
}

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): Settings in Qt Quick (qml/SettingsView.qml). Built from Cervin's own
/// setting registry, its translations and the owner's sorting (Cervin-classement-reglages.md):
/// global or for one game, and in Graphics three levels (Essentials, Advanced, Expert). Changes
/// apply at once. Since 2026-11-30 the other pages too: controls (the players, and their options;
/// mapping the buttons opens the classic page on that player), network, folders (game folders and
/// where Cervin keeps its data), interface and shortcuts.
class QuickSettingsBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList categories READ Categories CONSTANT)
    Q_PROPERTY(int category READ Category WRITE SetCategory NOTIFY changed)
    Q_PROPERTY(int level READ Level WRITE SetLevel NOTIFY changed)
    Q_PROPERTY(QString search READ Search WRITE SetSearch NOTIFY changed)
    Q_PROPERTY(QStringList scopes READ Scopes NOTIFY changed)
    Q_PROPERTY(int scope READ Scope WRITE SetScope NOTIFY changed)
    Q_PROPERTY(bool running READ Running NOTIFY changed)
    Q_PROPERTY(bool classic READ Classic NOTIFY changed)
    Q_PROPERTY(QVariantList levels READ Levels NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ Rows NOTIFY changed)
    Q_PROPERTY(int preset READ Preset NOTIFY changed)
    Q_PROPERTY(QString recoTitle READ RecoTitle NOTIFY changed)
    Q_PROPERTY(QVariantList reco READ Reco NOTIFY changed)
    /// The page's own block: players (controls), folders, shortcuts.
    Q_PROPERTY(QVariantMap extra READ Extra NOTIFY changed)

public:
    struct Hooks {
        std::function<void()> save;                 ///< write the global settings to disk
        std::function<bool()> emulation_running;
        std::function<void(u64 program_id, const std::function<bool()>& change)> with_game_settings;
        std::function<void()> open_classic;         ///< the classic Settings dialog
        std::function<void()> back;
        std::function<void()> add_folder;           ///< asks for a game folder and adds it
        std::function<void()> games_changed;        ///< the game folders changed: scan again
        std::function<void(int player)> open_controls; ///< the classic Controls page
        std::function<void()> hotkeys_changed;      ///< save and apply the shortcuts
        std::function<void(const QString& locale)> language_changed;
        HotkeyRegistry* hotkeys = nullptr;
    };

    QuickSettingsBridge(QObject* parent, Hooks hooks);
    ~QuickSettingsBridge() override;

    /// The view, or null when it could not load (the classic dialog is used then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);
    /// The games the scope list offers: {name, program id}.
    void SetGames(std::vector<std::pair<QString, u64>> games);
    /// Shows that game's settings (0: global), from its page.
    void ShowGame(u64 program_id);
    /// Reads the values again (opened, or a game started or stopped).
    void Reload();
    /// A game's own options (Settings > Games) for its page: rows as in `rows`, with the value
    /// the game plays with. Empty for a game without options of its own.
    [[nodiscard]] QVariantList GameOptions(u64 program_id);
    /// Changes one of GameOptions' rows: the game's own value when it has one, else the global
    /// value (the same one Settings > Games shows).
    void SetGameOption(u64 program_id, int row, const QVariant& value);

    [[nodiscard]] QStringList Categories() const;
    [[nodiscard]] int Category() const { return category; }
    [[nodiscard]] int Level() const { return level; }
    [[nodiscard]] QString Search() const { return search; }
    [[nodiscard]] QStringList Scopes() const;
    [[nodiscard]] int Scope() const { return scope; }
    [[nodiscard]] bool Running() const;
    [[nodiscard]] bool Classic() const;
    [[nodiscard]] QVariantList Levels() const;
    [[nodiscard]] QVariantList Rows() const { return rows; }
    [[nodiscard]] int Preset() const { return preset; }
    [[nodiscard]] QString RecoTitle() const { return reco_title; }
    [[nodiscard]] QVariantList Reco() const { return reco; }
    [[nodiscard]] QVariantMap Extra() const { return extra; }

    void SetCategory(int value);
    void SetLevel(int value);
    void SetSearch(const QString& value);
    void SetScope(int value);

    Q_INVOKABLE void setValue(int row, const QVariant& value);
    Q_INVOKABLE void resetToGlobal(int row);
    Q_INVOKABLE void applyPreset(int index);
    Q_INVOKABLE void togglePick(int index);
    Q_INVOKABLE void pickNone();
    Q_INVOKABLE void applyRecommended();
    Q_INVOKABLE void openClassic();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void configurePlayer(int player);
    Q_INVOKABLE void addFolder();
    Q_INVOKABLE void removeFolder(int index);
    Q_INVOKABLE void setDeepScan(int index, bool deep);
    Q_INVOKABLE void browsePath(int id);
    Q_INVOKABLE void setShortcut(int id, int key, int modifiers);
    Q_INVOKABLE void clearShortcut(int id);
    Q_INVOKABLE void resetShortcut(int id);

signals:
    void changed();

private:
    struct Entry {
        Settings::BasicSetting* setting;
        int category;
        int level;        ///< graphics: 0 essentials, 1 advanced, 2 expert
        bool global_only; ///< not shown for a game
        QString label;       ///< for settings without a translation of their own
        QString description;
        u64 game = 0;        ///< Games: the game the option belongs to
        QString group;       ///< Games: the part of that game's options (frame rate, picture...)
    };
    struct Recommendation {
        Settings::BasicSetting* setting;
        std::string value;
        QString why;
        bool picked = true;
    };

    void Rebuild();
    void BuildExtra();
    /// The choices of a text setting (network interface, language), as {values, texts}.
    [[nodiscard]] std::pair<QStringList, QStringList> Choices(const Settings::BasicSetting* setting) const;
    void BuildRecommendations();
    [[nodiscard]] QString EntryLabel(const Entry& entry) const;
    [[nodiscard]] QString EntryDescription(const Entry& entry) const;
    /// Puts the setting's control in `row` (kind, options, current; `choice_values` for a text
    /// setting with a list). False when it has no control in Qt Quick.
    bool FillControl(QVariantMap& row, QStringList& choice_values,
                     const Settings::BasicSetting* setting, const std::string& value) const;
    /// Puts what the details panel shows in `row["guide"]`: what the setting does, its effect in
    /// game, gains and costs, the recommendation and what each choice does (`value` marks the
    /// current one). Nothing when there is no text for it.
    void AddGuide(QVariantMap& row, const Settings::BasicSetting* setting,
                  const std::string& value) const;
    /// The text a control's value stands for, or nothing when it is out of range.
    [[nodiscard]] std::optional<std::string> TextFor(const Settings::BasicSetting* setting,
                                                     const QStringList& choices,
                                                     const QVariant& value) const;
    [[nodiscard]] static QString GameName(u64 program_id);
    [[nodiscard]] u64 ScopeGame() const;
    [[nodiscard]] QString ValueText(const Settings::BasicSetting* setting,
                                    const std::string& value) const;
    void Write(Settings::BasicSetting* setting, const std::string& value, bool reset);

    Hooks hooks;
    std::vector<Entry> entries;
    std::vector<int> shown;             ///< the entries in `rows`
    std::vector<std::pair<QString, u64>> games;
    std::unique_ptr<ConfigurationShared::TranslationMap> translations;
    std::unique_ptr<ConfigurationShared::ComboboxTranslationMap> enumerations;
    int category = 0;
    int level = 0;
    int scope = 0;
    int preset = 3;
    QString search;
    QVariantList rows;
    QString reco_title;
    QVariantList reco;
    std::vector<Recommendation> recommendations;
    QVariantMap extra;
    std::vector<QStringList> row_values;   ///< a text setting's choices, by row
    std::vector<int> option_entries;       ///< GameOptions' rows
    std::vector<QStringList> option_values;
    std::vector<std::pair<std::string, std::string>> shortcut_ids; ///< {group, action}, by id
    QString shortcut_conflict;
};

} // namespace FritchiiUi
