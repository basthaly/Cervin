// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <map>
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
    Q_PROPERTY(bool running READ Running NOTIFY changed)
    /// Shown over a running game (Escape menu): a "Back to the game" button.
    Q_PROPERTY(bool inGame READ InGame NOTIFY changed)
    Q_PROPERTY(bool classic READ Classic NOTIFY changed)
    Q_PROPERTY(QVariantList levels READ Levels NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ Rows NOTIFY changed)
    Q_PROPERTY(int preset READ Preset NOTIFY changed)
    Q_PROPERTY(QString recoTitle READ RecoTitle NOTIFY changed)
    Q_PROPERTY(QVariantList reco READ Reco NOTIFY changed)
    /// The page's own block: players (controls), folders, shortcuts.
    Q_PROPERTY(QVariantMap extra READ Extra NOTIFY changed)
    // A game's page, "This game's settings" (owner 2026-12-06: Settings only sets the global
    // values; a game's own values are set on its page). Three ways in (owner 2026-12-06: "rendre
    // la chose intuitive pour n'importe qui, en gardant un côté full modulaire"): by problem, by
    // theme, and every setting in a table.
    /// Every setting the game can have a value of its own for, with the value it plays with:
    /// rows as in `rows`, plus entry, theme, tier (0 essentials, 1 advanced, 2 expert), own,
    /// duplicate and globalText.
    Q_PROPERTY(QVariantList gameAll READ GameAll NOTIFY changed)
    /// The themes gameAll's rows are sorted in (picture, smoothness, stability, processor).
    Q_PROPERTY(QStringList gameThemes READ GameThemes NOTIFY changed)
    /// What can go wrong in a game, each with the changes that help: {label, icon, fixes:
    /// [{label, yours, proposed, gain, cost, done, undo}]}.
    Q_PROPERTY(QVariantList gameSymptoms READ GameSymptoms NOTIFY changed)
    /// How many settings the game has a value of its own for, different from the global one.
    Q_PROPERTY(int gameOwnCount READ GameOwnCount NOTIFY changed)
    /// Its own values that are the same as the global one: they keep the game from following a
    /// later change of the global value, mostly by mistake.
    Q_PROPERTY(QVariantList gameDuplicates READ GameDuplicates NOTIFY changed)
    /// How far the page opens: 0 problems only, 1 and the themes, 2 and the table. Remembered.
    Q_PROPERTY(int gameDoor READ GameDoor WRITE SetGameDoor NOTIFY changed)
    /// False while a game runs or when the game's settings could not be read.
    Q_PROPERTY(bool gameReady READ GameReady NOTIFY changed)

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
        std::function<void(u64 program_id)> open_game_page; ///< that game's page
        HotkeyRegistry* hotkeys = nullptr;
    };

    QuickSettingsBridge(QObject* parent, Hooks hooks);
    ~QuickSettingsBridge() override;

    /// The view, or null when it could not load (the classic dialog is used then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);
    /// The games the scope list offers: {name, program id}.
    void SetGames(std::vector<std::pair<QString, u64>> games);
    /// The game whose page is open: its settings for gameAll, gameSymptoms, gameDuplicates and
    /// the recommended settings.
    void SetPageGame(u64 program_id);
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
    [[nodiscard]] bool Running() const;
    [[nodiscard]] bool InGame() const {
        return in_game;
    }
    void SetInGame(bool value) {
        in_game = value;
        emit changed();
    }
    [[nodiscard]] bool Classic() const;
    [[nodiscard]] QVariantList Levels() const;
    [[nodiscard]] QVariantList Rows() const { return rows; }
    [[nodiscard]] int Preset() const { return preset; }
    [[nodiscard]] QString RecoTitle() const { return reco_title; }
    [[nodiscard]] QVariantList Reco() const { return reco; }
    [[nodiscard]] QVariantMap Extra() const { return extra; }
    [[nodiscard]] QVariantList GameAll() const { return game_all; }
    [[nodiscard]] QStringList GameThemes() const;
    [[nodiscard]] QVariantList GameSymptoms() const { return game_symptoms; }
    [[nodiscard]] int GameOwnCount() const { return game_own_count; }
    [[nodiscard]] QVariantList GameDuplicates() const { return game_duplicates; }
    [[nodiscard]] int GameDoor() const;
    void SetGameDoor(int value);
    [[nodiscard]] bool GameReady() const { return game_ready; }

    void SetCategory(int value);
    void SetLevel(int value);
    void SetSearch(const QString& value);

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
    /// The page game's own value of a setting (`entry`: a row's "entry"); the global value makes
    /// it follow the global value again.
    Q_INVOKABLE void setGameValue(int entry, const QVariant& value);
    /// The page game follows the global value of that setting again.
    Q_INVOKABLE void resetGameValue(int entry);
    /// Every duplicate of the page game follows the global value again.
    Q_INVOKABLE void cleanDuplicates();
    /// Gives the page game a symptom's fix; undoFix puts back what it had before.
    Q_INVOKABLE void tryFix(int symptom, int fix);
    Q_INVOKABLE void undoFix(int symptom, int fix);
    /// Every game with a value of its own for that row's setting follows the global value again
    /// (owner 2026-12-06: "pousser l'option dans les jeux").
    Q_INVOKABLE void pushToGames(int row);
    /// Opens a game's page (from a "different in N games" chip).
    Q_INVOKABLE void openGamePage(const QString& program_id);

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
    struct Step {
        std::string value;
        QString gain;
        QString cost;
    };
    /// A fix is a ladder (owner 2026-12-06: "en 1X si pas bon, passe en 0.75"): `steps` in the
    /// order Cervin proposes them, `order` ranks every value on the way so the next step is the
    /// first one ranked after the game's value. Without `order`, only the steps are ranked.
    struct Fix {
        Settings::BasicSetting* setting;
        std::vector<std::string> order;
        std::vector<Step> steps;
    };
    struct Symptom {
        QString label;
        QString icon;
        std::vector<Fix> fixes;
    };
    struct Recommendation {
        Settings::BasicSetting* setting;
        std::string value;
        QString why;
        bool picked = true;
    };

    void Rebuild();
    /// Which games have a value of their own for which setting (the "different in N games"
    /// chips): reads the games' settings files, so only when Settings opens.
    void ScanOverrides();
    /// gameAll, gameSymptoms and gameDuplicates for page_game.
    void BuildGameSettings();
    /// The symptoms and their fixes (gameSymptoms), in the current language.
    [[nodiscard]] std::vector<Symptom> MakeSymptoms() const;
    /// The step a fix proposes after the game's value, or none when it goes no further.
    [[nodiscard]] static const Step* NextStep(const Fix& fix, const std::string& current);
    /// The theme of a setting on a game's page (see gameThemes).
    [[nodiscard]] static int ThemeOf(const Settings::BasicSetting* setting);
    [[nodiscard]] int EntryOf(const Settings::BasicSetting* setting) const;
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
    [[nodiscard]] QString ValueText(const Settings::BasicSetting* setting,
                                    const std::string& value) const;
    /// Writes a global value, or (`game` not 0) a game's own value; `reset`: the game follows
    /// the global value again.
    void Write(Settings::BasicSetting* setting, const std::string& value, bool reset, u64 game = 0);

    Hooks hooks;
    std::vector<Entry> entries;
    std::vector<int> shown;             ///< the entries in `rows`
    std::vector<std::pair<QString, u64>> games;
    std::unique_ptr<ConfigurationShared::TranslationMap> translations;
    std::unique_ptr<ConfigurationShared::ComboboxTranslationMap> enumerations;
    int category = 0;
    int level = 0;
    u64 page_game = 0;
    bool game_ready = false;
    bool in_game = false;
    QVariantList game_all;
    QVariantList game_symptoms;
    QVariantList game_duplicates;
    int game_own_count = 0;
    std::vector<Symptom> symptoms;
    /// The value the page game had before a fix was tried (none: it followed the global value).
    std::map<const Settings::BasicSetting*, std::optional<std::string>> tried;
    /// Entry index -> the games with a value of their own for it.
    std::vector<std::vector<u64>> overridden_in;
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
