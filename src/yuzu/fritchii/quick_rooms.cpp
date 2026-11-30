// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_rooms.h"

#include <QAbstractItemModel>
#include <QBuffer>
#include <QPixmap>
#include <QQmlContext>
#include <QQuickWidget>
#include <QTimer>
#include <QTreeView>
#include <QUrl>

#include "common/logging.h"
#include "yuzu/multiplayer/lobby_p.h"

namespace FritchiiUi {
namespace {

QString IconUrl(const QVariant& value) {
    QPixmap pixmap = value.value<QPixmap>();
    if (pixmap.isNull()) {
        if (const QImage image = value.value<QImage>(); !image.isNull()) {
            pixmap = QPixmap::fromImage(image);
        }
    }
    if (pixmap.isNull()) {
        return {};
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    pixmap.scaled(88, 88, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

} // namespace

QuickRoomsBridge::QuickRoomsBridge(QTreeView* table_) : QObject(table_), table{table_} {
    reload_timer = new QTimer(this);
    reload_timer->setSingleShot(true);
    reload_timer->setInterval(150);
    connect(reload_timer, &QTimer::timeout, this, &QuickRoomsBridge::Reload);
    if (QAbstractItemModel* const model = table->model()) {
        const auto later = [this] { reload_timer->start(); };
        connect(model, &QAbstractItemModel::modelReset, this, later);
        connect(model, &QAbstractItemModel::rowsInserted, this, later);
        connect(model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(model, &QAbstractItemModel::layoutChanged, this, later);
        connect(model, &QAbstractItemModel::dataChanged, this, later);
    }
    Reload();
}

QQuickWidget* QuickRoomsBridge::MakeView(QWidget* parent) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    view->setMinimumHeight(240);
    view->setClearColor(QColor(0x11, 0x11, 0x13));
    view->rootContext()->setContextProperty(QStringLiteral("lobby"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/RoomsView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Public rooms (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        return nullptr;
    }
    return view;
}

void QuickRoomsBridge::Reload() {
    rooms.clear();
    QAbstractItemModel* const model = table ? table->model() : nullptr;
    if (model == nullptr) {
        emit changed();
        return;
    }
    for (int row = 0; row < model->rowCount(); ++row) {
        const QModelIndex name = model->index(row, Column::ROOM_NAME);
        const QModelIndex game = model->index(row, Column::GAME_NAME);
        const QModelIndex members = model->index(row, Column::MEMBER);
        const QModelIndex host = model->index(row, Column::HOST);
        const int players = members.data(LobbyItemMemberList::MemberListRole).toList().size();
        const int slot_count = members.data(LobbyItemMemberList::MaxPlayerRole).toInt();
        QVariantMap room;
        room[QStringLiteral("row")] = row;
        room[QStringLiteral("name")] = name.data(LobbyItemName::NameRole).toString().simplified();
        room[QStringLiteral("locked")] = name.data(LobbyItemName::PasswordRole).toBool();
        room[QStringLiteral("game")] = game.data(LobbyItemGame::GameNameRole).toString().simplified();
        room[QStringLiteral("icon")] = IconUrl(game.data(LobbyItemGame::GameIconRole));
        room[QStringLiteral("host")] = host.data(LobbyItemHost::HostUsernameRole).toString().simplified();
        room[QStringLiteral("players")] = players;
        room[QStringLiteral("slots")] = slot_count;
        room[QStringLiteral("full")] = slot_count > 0 && players >= slot_count;
        rooms.append(room);
    }
    emit changed();
}

void QuickRoomsBridge::join(int row) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        QAbstractItemModel* const model = table ? table->model() : nullptr;
        if (model == nullptr || row < 0 || row >= model->rowCount()) {
            return;
        }
        const QModelIndex index = model->index(row, 0);
        table->setCurrentIndex(index);
        emit table->doubleClicked(index);
    });
}

} // namespace FritchiiUi
