// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QVariant>

class QQuickWidget;
class QTimer;
class QTreeView;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30, the mockup): the public rooms as cards in Qt Quick
/// (qml/RoomsView.qml), in place of the lobby's table. The rooms come from the lobby's own
/// (filtered, sorted) model, so its search and filter chips still apply; Join does what a double
/// click on the table did (password prompt included).
class QuickRoomsBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rooms READ Rooms NOTIFY changed)

public:
    QuickRoomsBridge(QTreeView* table);

    /// The view, or null when it could not load (the table stays then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);

    [[nodiscard]] QVariantList Rooms() const { return rooms; }

    Q_INVOKABLE void join(int row);

signals:
    void changed();

private:
    void Reload();

    QPointer<QTreeView> table;
    QVariantList rooms;
    QTimer* reload_timer = nullptr;
};

} // namespace FritchiiUi
