// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_form.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QQmlContext>
#include <QQuickWidget>
#include <QSpinBox>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>

#include "common/logging.h"

namespace FritchiiUi {
namespace {

QString KindOf(QWidget* widget) {
    if (qobject_cast<QLineEdit*>(widget) != nullptr) {
        return QStringLiteral("text");
    }
    if (qobject_cast<QComboBox*>(widget) != nullptr) {
        return QStringLiteral("choice");
    }
    if (qobject_cast<QSpinBox*>(widget) != nullptr) {
        return QStringLiteral("number");
    }
    if (qobject_cast<QTextEdit*>(widget) != nullptr ||
        qobject_cast<QPlainTextEdit*>(widget) != nullptr) {
        return QStringLiteral("multiline");
    }
    if (qobject_cast<QCheckBox*>(widget) != nullptr) {
        return QStringLiteral("check");
    }
    if (qobject_cast<QAbstractItemView*>(widget) != nullptr) {
        return QStringLiteral("list");
    }
    return QStringLiteral("button");
}

// The classic contents out of sight, still working: widgets hidden, spacers flattened.
void HideLayout(QLayout* layout) {
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem* const item = layout->itemAt(i);
        if (QWidget* const widget = item->widget()) {
            widget->hide();
        } else if (QLayout* const inner = item->layout()) {
            HideLayout(inner);
        } else if (QSpacerItem* const spacer = item->spacerItem()) {
            spacer->changeSize(0, 0, QSizePolicy::Fixed, QSizePolicy::Fixed);
        }
    }
    layout->invalidate();
}

} // namespace

QuickFormBridge::QuickFormBridge(QDialog* dialog_, QString intro_)
    : QObject(dialog_), dialog{dialog_}, intro{std::move(intro_)} {}

void QuickFormBridge::AddField(const QString& id, const QString& label, QWidget* widget,
                               const QString& hint, bool wide) {
    if (widget == nullptr) {
        return;
    }
    QVariantMap field{{QStringLiteral("id"), id},
                      {QStringLiteral("label"), label},
                      {QStringLiteral("hint"), hint},
                      {QStringLiteral("wide"), wide},
                      {QStringLiteral("kind"), KindOf(widget)}};
    if (auto* const line = qobject_cast<QLineEdit*>(widget)) {
        field[QStringLiteral("password")] = line->echoMode() != QLineEdit::Normal;
        field[QStringLiteral("placeholder")] = line->placeholderText();
        field[QStringLiteral("maxLength")] = line->maxLength();
    } else if (auto* const spin = qobject_cast<QSpinBox*>(widget)) {
        field[QStringLiteral("min")] = spin->minimum();
        field[QStringLiteral("max")] = spin->maximum();
    } else if (auto* const list = qobject_cast<QAbstractItemView*>(widget)) {
        QStringList columns;
        if (QAbstractItemModel* const model = list->model()) {
            for (int column = 0; column < model->columnCount(); ++column) {
                columns << model->headerData(column, Qt::Horizontal).toString();
            }
        }
        field[QStringLiteral("columns")] = columns;
    }
    fields.push_back(field);
    entries.push_back({id, widget});
}

void QuickFormBridge::AddAction(const QString& id, QAbstractButton* button, bool primary,
                                bool danger) {
    if (button == nullptr) {
        return;
    }
    actions.push_back(QVariantMap{{QStringLiteral("id"), id},
                                  {QStringLiteral("primary"), primary},
                                  {QStringLiteral("danger"), danger}});
    entries.push_back({id, button});
}

bool QuickFormBridge::Install() {
    if (dialog == nullptr) {
        return false;
    }
    auto* const box = qobject_cast<QBoxLayout*>(dialog->layout());
    if (box == nullptr) {
        return false;
    }
    Read();
    view = new QQuickWidget(dialog);
    view->setObjectName(QStringLiteral("CervinFormView"));
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    view->setMinimumSize(420, 260);
    view->setClearColor(QColor(0x11, 0x11, 0x13));
    view->rootContext()->setContextProperty(QStringLiteral("form"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/FormView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Form (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        view = nullptr;
        return false;
    }
    HideLayout(box);
    box->addWidget(view, 1);
    view->show();

    // The classic widgets change on their own too (a button disabled while it works, a list
    // filled from the network): read them a few times a second while the view shows.
    poll = new QTimer(this);
    poll->setInterval(250);
    connect(poll, &QTimer::timeout, this, [this] {
        if (view != nullptr && view->isVisible()) {
            Read();
        }
    });
    poll->start();
    return true;
}

QWidget* QuickFormBridge::Find(const QString& id) const {
    for (const Entry& entry : entries) {
        if (entry.id == id) {
            return entry.widget;
        }
    }
    return nullptr;
}

void QuickFormBridge::Read() {
    QVariantMap next;
    for (const Entry& entry : entries) {
        QWidget* const widget = entry.widget;
        if (widget == nullptr) {
            continue;
        }
        QVariantMap item{{QStringLiteral("enabled"), widget->isEnabled()}};
        if (auto* const line = qobject_cast<QLineEdit*>(widget)) {
            item[QStringLiteral("value")] = line->text();
        } else if (auto* const combo = qobject_cast<QComboBox*>(widget)) {
            QStringList options;
            for (int i = 0; i < combo->count(); ++i) {
                options << combo->itemText(i);
            }
            item[QStringLiteral("options")] = options;
            item[QStringLiteral("value")] = combo->currentIndex();
        } else if (auto* const spin = qobject_cast<QSpinBox*>(widget)) {
            item[QStringLiteral("value")] = spin->value();
        } else if (auto* const text = qobject_cast<QTextEdit*>(widget)) {
            item[QStringLiteral("value")] = text->toPlainText();
        } else if (auto* const plain = qobject_cast<QPlainTextEdit*>(widget)) {
            item[QStringLiteral("value")] = plain->toPlainText();
        } else if (auto* const check = qobject_cast<QCheckBox*>(widget)) {
            item[QStringLiteral("value")] = check->isChecked();
            item[QStringLiteral("text")] = check->text();
        } else if (auto* const list = qobject_cast<QAbstractItemView*>(widget)) {
            QVariantList rows;
            if (QAbstractItemModel* const model = list->model()) {
                for (int row = 0; row < model->rowCount(); ++row) {
                    QStringList cells;
                    for (int column = 0; column < model->columnCount(); ++column) {
                        cells << model->index(row, column).data().toString();
                    }
                    rows.push_back(cells);
                }
            }
            item[QStringLiteral("rows")] = rows;
            item[QStringLiteral("value")] = list->currentIndex().row();
        } else if (auto* const button = qobject_cast<QAbstractButton*>(widget)) {
            item[QStringLiteral("text")] = button->text();
        }
        next[entry.id] = item;
    }
    if (next != state) {
        state = std::move(next);
        emit stateChanged();
    }
}

void QuickFormBridge::setText(const QString& id, const QString& text) {
    QWidget* const widget = Find(id);
    if (auto* const line = qobject_cast<QLineEdit*>(widget)) {
        if (line->text() != text) {
            line->setText(text);
            // As typed: the dialogs read isModified() (the port falls back to the default
            // when it was not touched).
            line->setModified(true);
        }
    } else if (auto* const edit = qobject_cast<QTextEdit*>(widget)) {
        if (edit->toPlainText() != text) {
            edit->setPlainText(text);
        }
    } else if (auto* const plain = qobject_cast<QPlainTextEdit*>(widget)) {
        if (plain->toPlainText() != text) {
            plain->setPlainText(text);
        }
    }
    Read();
}

void QuickFormBridge::setIndex(const QString& id, int index) {
    if (auto* const combo = qobject_cast<QComboBox*>(Find(id))) {
        combo->setCurrentIndex(index);
    }
    Read();
}

void QuickFormBridge::setNumber(const QString& id, int value) {
    if (auto* const spin = qobject_cast<QSpinBox*>(Find(id))) {
        spin->setValue(value);
    }
    Read();
}

void QuickFormBridge::setChecked(const QString& id, bool checked) {
    if (auto* const button = qobject_cast<QAbstractButton*>(Find(id))) {
        button->setChecked(checked);
    }
    Read();
}

void QuickFormBridge::select(const QString& id, int row) {
    if (auto* const list = qobject_cast<QAbstractItemView*>(Find(id))) {
        if (QAbstractItemModel* const model = list->model(); model != nullptr && row >= 0 &&
                                                             row < model->rowCount()) {
            const QModelIndex index = model->index(row, 0);
            list->setCurrentIndex(index);
            emit list->clicked(index); // the dialogs enable their buttons on a click
        }
    }
    Read();
}

void QuickFormBridge::press(const QString& id) {
    // After the QML handler has returned: the button may open a message box (its own event
    // loop), and a view item deleted meanwhile with its handler running makes Qt abort.
    QTimer::singleShot(0, this, [this, id] {
        if (auto* const button = qobject_cast<QAbstractButton*>(Find(id));
            button != nullptr && button->isEnabled()) {
            button->click();
        }
        Read();
    });
}

} // namespace FritchiiUi
