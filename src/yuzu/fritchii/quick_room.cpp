// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_room.h"

#include <QTimer>
#include <QAbstractItemModel>
#include <QLineEdit>
#include <QPushButton>
#include <QQmlContext>
#include <QQuickWidget>
#include <QTextEdit>
#include <QTreeView>
#include <QUrl>

#include "common/logging.h"

namespace FritchiiUi {
namespace {
QuickRoomBridge* g_room = nullptr; ///< the room view shown (one room at a time)
constexpr int MaxMessages = 300;
// multiplayer_look.cpp's player colours, the same for a nickname everywhere.
constexpr const char* Colors[] = {"#a78bfa", "#f59e0b", "#38bdf8", "#f472b6",
                                  "#4ade80", "#fb923c", "#2dd4bf", "#e879f9"};
QString ColorOf(const QString& nickname) {
    return QString::fromLatin1(Colors[qHash(nickname) % 8]);
}
} // namespace

QuickRoomBridge::QuickRoomBridge(QWidget* chat_) : QObject(chat_), chat{chat_} {
    player_view = chat->findChild<QTreeView*>(QStringLiteral("player_view"));
    line = chat->findChild<QLineEdit*>(QStringLiteral("chat_message"));
    send_button = chat->findChild<QPushButton*>(QStringLiteral("send_message"));
    history = chat->findChild<QTextEdit*>(QStringLiteral("chat_history"));
    if (player_view != nullptr && player_view->model() != nullptr) {
        QAbstractItemModel* const model = player_view->model();
        const auto later = [this] { ReadPlayers(); };
        connect(model, &QAbstractItemModel::modelReset, this, later);
        connect(model, &QAbstractItemModel::rowsInserted, this, later);
        connect(model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(model, &QAbstractItemModel::dataChanged, this, later);
    }
    // The classic chat clears its history on each join: so does the view.
    if (history != nullptr) {
        connect(history, &QTextEdit::textChanged, this, [this] {
            if (history->document()->isEmpty() && !messages.isEmpty()) {
                messages.clear();
                emit messagesChanged();
            }
        });
    }
    g_room = this;
    ReadPlayers();
}

QuickRoomBridge::~QuickRoomBridge() {
    if (g_room == this) {
        g_room = nullptr;
    }
}

QQuickWidget* QuickRoomBridge::MakeView(QWidget* parent) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    view->setMinimumHeight(300);
    view->setClearColor(QColor(0x11, 0x11, 0x13));
    view->rootContext()->setContextProperty(QStringLiteral("room"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/RoomView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Room (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        return nullptr;
    }
    return view;
}

void QuickRoomBridge::SetSelf(const QString& nickname, int slot_count_) {
    if (self != nickname || slot_count != slot_count_) {
        self = nickname;
        slot_count = slot_count_;
        ReadPlayers();
    }
}

void QuickRoomBridge::Post(const QVariantMap& message) {
    if (g_room == nullptr) {
        return;
    }
    g_room->messages.append(message);
    while (g_room->messages.size() > MaxMessages) {
        g_room->messages.removeFirst();
    }
    emit g_room->messagesChanged();
}

void QuickRoomBridge::ReadPlayers() {
    players.clear();
    QAbstractItemModel* const model = player_view ? player_view->model() : nullptr;
    if (model != nullptr) {
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            // chat_room.cpp's PlayerListItem roles: nickname UserRole + 1, game UserRole + 4.
            const QString nickname = index.data(Qt::UserRole + 1).toString();
            QVariantMap player;
            player[QStringLiteral("name")] = nickname;
            player[QStringLiteral("game")] = index.data(Qt::UserRole + 4).toString();
            player[QStringLiteral("you")] = !self.isEmpty() && nickname == self;
            player[QStringLiteral("color")] = ColorOf(nickname);
            players.append(player);
        }
    }
    emit playersChanged();
}

void QuickRoomBridge::send(const QString& text) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (line == nullptr || send_button == nullptr || text.trimmed().isEmpty()) {
            return;
        }
        line->setText(text);
        send_button->click();
    });
}

} // namespace FritchiiUi
