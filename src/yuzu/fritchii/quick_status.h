// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariant>

class QQuickWidget;
class QStatusBar;
class QTimer;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): the status bar in Qt Quick (qml/StatusBarView.qml), drawn over the
/// classic one. The classic labels and buttons stay underneath, laid out and updated as before;
/// the view shows what they show (a few times a second while the bar is visible) and hands its
/// clicks, right clicks and wheel turns to them.
class QuickStatusBar : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ Items NOTIFY changed)
    Q_PROPERTY(QString message READ Message NOTIFY changed)

public:
    /// Over `bar`; false when the view could not load (the classic bar shows then).
    static bool Install(QStatusBar* bar);

    [[nodiscard]] QVariantList Items() const { return items; }
    [[nodiscard]] QString Message() const { return message; }

    Q_INVOKABLE void click(int id);
    Q_INVOKABLE void menu(int id);
    Q_INVOKABLE void wheel(int id, int delta);
    /// Shows `text` as a tooltip at (x, y) in the view, or hides it when empty.
    Q_INVOKABLE void tip(const QString& text, qreal x, qreal y);

signals:
    void changed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    explicit QuickStatusBar(QStatusBar* bar);
    bool Load();
    void Read();
    void Place();
    QWidget* Widget(int id) const;

    QStatusBar* bar;
    QQuickWidget* view = nullptr;
    QTimer* timer = nullptr;
    QList<QPointer<QWidget>> widgets; ///< the items' widgets (an item's id)
    QHash<qint64, QString> images;    ///< pixmaps as data URLs, by cache key
    QVariantList items;
    QString message;
};

} // namespace FritchiiUi
