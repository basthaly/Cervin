// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_rail.h"

#include <QEvent>
#include <QQmlContext>
#include <QQuickWidget>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>

#include "common/logging.h"

namespace FritchiiUi {

QuickRailBridge::QuickRailBridge(QWidget* rail, const QList<QToolButton*>& buttons_)
    : QObject(rail) {
    for (QToolButton* const button : buttons_) {
        buttons.append(button);
        connect(button, &QToolButton::toggled, this, &QuickRailBridge::Read);
    }
    Read();
}

QQuickWidget* QuickRailBridge::MakeView(QWidget* parent) {
    view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0a, 0x0a, 0x0c));
    view->rootContext()->setContextProperty(QStringLiteral("rail"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/RailView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Rail (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        view = nullptr;
        return nullptr;
    }
    return view;
}

void QuickRailBridge::Read() {
    items.clear();
    for (int i = 0; i < buttons.size(); ++i) {
        QToolButton* const button = buttons[i];
        if (button == nullptr || button->property("cervinRailHidden").toBool()) {
            continue;
        }
        QVariantMap item;
        item[QStringLiteral("index")] = i;
        item[QStringLiteral("icon")] = button->property("cervinIcon").toString();
        item[QStringLiteral("tip")] = button->toolTip();
        item[QStringLiteral("checked")] = button->isCheckable() && button->isChecked();
        item[QStringLiteral("bottom")] = button->property("cervinRailBottom").toBool();
        items.append(item);
    }
    emit changed();
}

void QuickRailBridge::click(int index) {
    if (index < 0 || index >= buttons.size() || buttons[index] == nullptr) {
        return;
    }
    // Later: a click can open a page that runs its own event loop.
    QTimer::singleShot(0, buttons[index], [button = buttons[index], this] {
        if (button != nullptr) {
            button->click();
            Read(); // a button made checkable by the page that opened, or not any more
        }
    });
}

void QuickRailBridge::tip(const QString& text, qreal x, qreal y) {
    if (text.isEmpty() || view == nullptr) {
        QToolTip::hideText();
        return;
    }
    QToolTip::showText(view->mapToGlobal(QPoint(static_cast<int>(x), static_cast<int>(y))), text,
                       view);
}

} // namespace FritchiiUi
