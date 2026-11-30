// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QVariant>

class QLineEdit;
class QPushButton;
class QQuickWidget;
class QTextEdit;
class QTreeView;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): the room's chat and players in Qt Quick (qml/RoomView.qml), over the
/// classic chat widget, which stays (hidden) to receive and send: its messages reach this view
/// through ChatMessageHtml / ChatStatusHtml, its player list through its model, and Send types
/// into its line and presses its button.
class QuickRoomBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList messages READ Messages NOTIFY messagesChanged)
    Q_PROPERTY(QVariantList players READ Players NOTIFY playersChanged)
    Q_PROPERTY(int slotCount READ SlotCount NOTIFY playersChanged)

public:
    explicit QuickRoomBridge(QWidget* chat);
    ~QuickRoomBridge() override;

    /// The view, or null when it could not load (the classic chat stays then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);
    void SetSelf(const QString& nickname, int slot_count);

    [[nodiscard]] QVariantList Messages() const { return messages; }
    [[nodiscard]] QVariantList Players() const { return players; }
    [[nodiscard]] int SlotCount() const { return slot_count; }

    /// A chat line or a room event, from the classic chat (multiplayer_look.cpp).
    static void Post(const QVariantMap& message);

    Q_INVOKABLE void send(const QString& text);

signals:
    void messagesChanged();
    void playersChanged();

private:
    void ReadPlayers();

    QPointer<QWidget> chat;
    QPointer<QTreeView> player_view;
    QPointer<QLineEdit> line;
    QPointer<QPushButton> send_button;
    QPointer<QTextEdit> history;
    QVariantList messages;
    QVariantList players;
    QString self;
    int slot_count = 0;
};

} // namespace FritchiiUi
