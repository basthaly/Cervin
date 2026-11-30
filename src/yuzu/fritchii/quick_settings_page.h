// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QObject>
#include <QVariant>

#include "common/common_types.h"
#include "qt_common/config/shared_translation.h"

class QQuickWidget;
class QWidget;

namespace Settings {
class BasicSetting;
}

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): Settings in Qt Quick (qml/SettingsView.qml). Built from Cervin's own
/// setting registry, its translations and the owner's sorting (Cervin-classement-reglages.md):
/// global or for one game, and in Graphics three levels (Essentials, Advanced, Expert). Changes
/// apply at once. The pages with their own tools (controls, network, folders, interface,
/// shortcuts) still open the classic Settings dialog.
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

public:
    struct Hooks {
        std::function<void()> save;                 ///< write the global settings to disk
        std::function<bool()> emulation_running;
        std::function<void(u64 program_id, const std::function<bool()>& change)> with_game_settings;
        std::function<void()> open_classic;         ///< the classic Settings dialog
        std::function<void()> back;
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

signals:
    void changed();

private:
    struct Entry {
        Settings::BasicSetting* setting;
        int category;
        int level;        ///< graphics: 0 essentials, 1 advanced, 2 expert
        bool global_only; ///< not shown for a game
    };
    struct Recommendation {
        Settings::BasicSetting* setting;
        std::string value;
        QString why;
        bool picked = true;
    };

    void Rebuild();
    void BuildRecommendations();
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
};

} // namespace FritchiiUi
