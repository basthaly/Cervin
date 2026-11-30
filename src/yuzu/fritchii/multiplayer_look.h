// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

class QDialog;
class QWidget;

namespace Core {
class System;
}

// Cervin (owner 2026-11-29): the multiplayer pages as the owner's mockup draws them. A header with
// Back on the left and the room's buttons on the right ("Leave Room" in red, away from the
// window's own close button), the chat and the player list as cards, the public rooms with filter
// chips, and the offer to give the Switch profile the room nickname: games show the profile's name,
// not the nickname ("Fritchii" from an old version). Only for the Fritchii UI; the multiplayer
// files call in here.
namespace FritchiiUi {

/// The Multiplayer button (rail, in-game strip; owner 2026-11-29: a page, not a small menu): the
/// current room when the player is in one, else the public rooms with Join by address and Create
/// a room. `any` is any widget of the main window.
void OpenMultiplayer(QWidget* any);

/// The system whose profile is renamed (MultiplayerState's).
void SetMultiplayerSystem(Core::System* system);

/// ClientRoomWindow, once built.
void StyleRoomPage(QDialog* room);
/// ClientRoomWindow after a room update, connected.
void UpdateRoomPage(QDialog* room, const QString& name, const QString& game, int members,
                    int slot_count, const QString& nickname);
/// Lobby, HostRoomWindow, DirectConnectWindow, once built.
void StyleLobbyPage(QDialog* lobby);
void StyleHostPage(QDialog* host);
void StyleDirectConnectPage(QDialog* page);
/// Cervin (owner 2026-11-30): the room's ban list as a page, in Qt Quick.
void StyleModerationPage(QDialog* page);

/// A chat line: the name in the player's colour, the time in grey, the message under them (a
/// tinted line when it mentions the player). Plain text in, HTML out.
[[nodiscard]] QString ChatMessageHtml(const QString& time, const QString& nickname,
                                      const QString& name, const QString& message, bool ping);
/// A room event (joined, left...), grey and centred.
[[nodiscard]] QString ChatStatusHtml(const QString& time, const QString& message);

} // namespace FritchiiUi
