// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <QObject>
#include <QPointer>
#include <QVariant>

class QAbstractButton;
class QDialog;
class QQuickWidget;
class QTimer;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): a small classic form (Create a room, Join by address, Moderation)
/// drawn in Qt Quick (qml/FormView.qml). The classic widgets stay, hidden, as the source of truth:
/// the view writes into them and presses their buttons, so the dialog's own checks and network
/// code run unchanged. Fields: line edits (text or password), combo boxes, spin boxes, text edits,
/// check boxes and item views (a list with a selection); actions: push buttons.
class QuickFormBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString intro READ Intro CONSTANT)
    Q_PROPERTY(QVariantList fields READ Fields CONSTANT)
    Q_PROPERTY(QVariantList actions READ Actions CONSTANT)
    Q_PROPERTY(QVariantMap state READ State NOTIFY stateChanged)

public:
    QuickFormBridge(QDialog* dialog, QString intro);

    /// A field, in reading order; `wide` takes the whole row (two columns otherwise).
    void AddField(const QString& id, const QString& label, QWidget* widget,
                  const QString& hint = {}, bool wide = false);
    /// A button at the bottom, right-aligned in the order given.
    void AddAction(const QString& id, QAbstractButton* button, bool primary = false,
                   bool danger = false);
    /// Shows the view in place of the dialog's own contents (hidden, kept working). False, with
    /// the classic form left as it was, when the view could not load.
    bool Install();

    [[nodiscard]] QString Intro() const { return intro; }
    [[nodiscard]] QVariantList Fields() const { return fields; }
    [[nodiscard]] QVariantList Actions() const { return actions; }
    [[nodiscard]] QVariantMap State() const { return state; }

    Q_INVOKABLE void setText(const QString& id, const QString& text);
    Q_INVOKABLE void setIndex(const QString& id, int index);
    Q_INVOKABLE void setNumber(const QString& id, int value);
    Q_INVOKABLE void setChecked(const QString& id, bool checked);
    Q_INVOKABLE void select(const QString& id, int row);
    Q_INVOKABLE void press(const QString& id);

signals:
    void stateChanged();

private:
    struct Entry {
        QString id;
        QPointer<QWidget> widget;
    };
    [[nodiscard]] QWidget* Find(const QString& id) const;
    void Read();

    QPointer<QDialog> dialog;
    QString intro;
    QVariantList fields;
    QVariantList actions;
    QVariantMap state;
    std::vector<Entry> entries;
    QTimer* poll = nullptr;
    QQuickWidget* view = nullptr;
};

} // namespace FritchiiUi
