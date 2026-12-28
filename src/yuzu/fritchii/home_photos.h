// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <set>

#include <QPixmap>
#include <QString>
#include <QStringList>

#include "common/common_types.h"

namespace FritchiiUi {

/// The Matterhorn, drawn: what a game without a picture gets as its cover, and any game as its
/// background until the player picks a photo. `palette` is one of PeakPalettes.
constexpr int PeakPalettes = 6;
[[nodiscard]] QPixmap PeakCover(int palette, int size);
[[nodiscard]] QPixmap PeakBackground(int palette, int width);

/// A background: a photo's name, or "peak:<n>" for a drawn one; `position` is the part kept when
/// it is cropped (0 top, 100 bottom).
struct HomeBackground {
    QString photo;
    int position = 50;
};

/// The player's own pictures on the home screen (owner 2026-12-27): per game a cover, a background
/// and an album, and optionally one background for every game. The photos are copied (as JPEG, at
/// most 2560 pixels wide) into <user folder>/photos, listed in photos/photos.json; the player's own
/// files are only read.
class HomePhotos {
public:
    using Background = HomeBackground;
    struct Game {
        QString cover;
        Background background;
        QStringList album;
    };

    explicit HomePhotos(std::filesystem::path folder);

    /// A game's key: its program ID and file name (two dumps of a game share the ID).
    [[nodiscard]] static QString Key(u64 program_id, const QString& path);

    /// The library's keys. A game whose file was renamed (an update) keeps its photos: one without
    /// any reads those of a listed key with its program ID that no game has any more.
    void SetKnown(std::set<QString> keys);

    [[nodiscard]] Game Get(const QString& key) const;
    [[nodiscard]] const std::optional<Background>& Common() const {
        return common;
    }
    /// A photo's file; empty when it is gone.
    [[nodiscard]] QString File(const QString& photo) const;

    /// Copies an image into the game's album (once). Its name, or empty: not an image Qt reads.
    QString Add(const QString& key, const QString& source);
    void SetCover(const QString& key, const QString& photo);
    /// Of the game, or of every game while there is a common one.
    void SetBackground(const QString& key, const QString& photo);
    void SetPosition(const QString& key, int position);
    void SetCommon(std::optional<Background> background);
    /// Out of the album; the copy is deleted, and what showed it goes back to the default.
    void Remove(const QString& key, const QString& photo);

    /// The home screen's library as a list instead of covers.
    [[nodiscard]] bool List() const {
        return list;
    }
    void SetList(bool list_);

private:
    [[nodiscard]] QString Source(const QString& key) const;
    Game& Edit(const QString& key);
    void Load();
    void Save() const;

    std::filesystem::path folder;
    std::map<QString, Game> games;
    std::set<QString> known;
    std::optional<Background> common;
    bool list = false;
};

} // namespace FritchiiUi
