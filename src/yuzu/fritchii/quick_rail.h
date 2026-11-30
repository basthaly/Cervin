// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QVariant>

class QQuickWidget;
class QToolButton;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): the rail on the left in Qt Quick (qml/RailView.qml). Its buttons
/// stay, hidden, as the source of truth: pages light and dim them (ShowAsPage, Home::SyncRail)
/// and listen to their clicks; the view shows their state and clicks them.
class QuickRailBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ Items NOTIFY changed)

public:
    /// `buttons` from the top; those with the property "cervinRailBottom" go to the bottom.
    QuickRailBridge(QWidget* rail, const QList<QToolButton*>& buttons);

    /// The view, or null when it could not load (the buttons show then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);

    [[nodiscard]] QVariantList Items() const { return items; }

    Q_INVOKABLE void click(int index);
    /// Shows `text` as a tooltip at (x, y) in the view, or hides it when empty.
    Q_INVOKABLE void tip(const QString& text, qreal x, qreal y);

signals:
    void changed();

private:
    void Read();

    QList<QPointer<QToolButton>> buttons;
    QPointer<QQuickWidget> view;
    QVariantList items;
};

} // namespace FritchiiUi
