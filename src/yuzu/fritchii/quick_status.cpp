// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_status.h"

#include <algorithm>

#include <QAbstractButton>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QLabel>
#include <QQmlContext>
#include <QQuickWidget>
#include <QStatusBar>
#include <QTextDocument>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QWheelEvent>

#include "common/logging.h"

namespace FritchiiUi {

bool QuickStatusBar::Install(QStatusBar* bar) {
    auto* bridge = new QuickStatusBar(bar);
    if (!bridge->Load()) {
        delete bridge;
        return false;
    }
    return true;
}

QuickStatusBar::QuickStatusBar(QStatusBar* bar_) : QObject(bar_), bar{bar_} {
    timer = new QTimer(this);
    timer->setInterval(250);
    connect(timer, &QTimer::timeout, this, &QuickStatusBar::Read);
}

bool QuickStatusBar::Load() {
    view = new QQuickWidget(bar);
    view->setObjectName(QStringLiteral("CervinStatusView"));
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0c, 0x0c, 0x0f));
    view->rootContext()->setContextProperty(QStringLiteral("status"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/StatusBarView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Status bar (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        view = nullptr;
        return false;
    }
    bar->installEventFilter(this);
    Place();
    if (bar->isVisible()) {
        timer->start();
    }
    Read();
    return true;
}

bool QuickStatusBar::eventFilter(QObject* watched, QEvent* event) {
    if (watched == bar) {
        switch (event->type()) {
        case QEvent::Resize:
        case QEvent::ChildAdded:
            // Widgets added later stack above the view: it goes back on top.
            QTimer::singleShot(0, this, &QuickStatusBar::Place);
            break;
        case QEvent::Show:
            timer->start();
            QTimer::singleShot(0, this, &QuickStatusBar::Read);
            break;
        case QEvent::Hide:
            timer->stop();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void QuickStatusBar::Place() {
    if (view == nullptr) {
        return;
    }
    view->setGeometry(bar->rect());
    view->raise();
}

QWidget* QuickStatusBar::Widget(int id) const {
    return id >= 0 && id < widgets.size() ? widgets[id].data() : nullptr;
}

void QuickStatusBar::Read() {
    QList<QWidget*> shown;
    for (QObject* const child : bar->children()) {
        auto* const widget = qobject_cast<QWidget*>(child);
        if (widget == nullptr || widget == view || widget->isWindow() ||
            !widget->isVisibleTo(bar) || widget->width() <= 0) {
            continue;
        }
        if (widget->inherits("QSizeGrip")) {
            continue;
        }
        shown.append(widget);
    }
    std::sort(shown.begin(), shown.end(),
              [](const QWidget* a, const QWidget* b) { return a->x() < b->x(); });

    widgets.clear();
    QVariantList next;
    for (QWidget* const widget : shown) {
        QVariantMap item;
        item[QStringLiteral("id")] = static_cast<int>(widgets.size());
        item[QStringLiteral("tip")] = widget->toolTip();
        // A label with its own style (Profiling, a warning) stands out.
        item[QStringLiteral("alert")] = !widget->styleSheet().isEmpty();
        if (auto* const button = qobject_cast<QAbstractButton*>(widget)) {
            item[QStringLiteral("kind")] = QStringLiteral("button");
            item[QStringLiteral("text")] = button->text();
            item[QStringLiteral("checked")] = button->isCheckable() && button->isChecked();
            item[QStringLiteral("enabled")] = button->isEnabled();
        } else if (auto* const label = qobject_cast<QLabel*>(widget)) {
            const QPixmap pixmap = label->pixmap();
            QString text = label->text();
            if (Qt::mightBeRichText(text)) {
                QTextDocument document;
                document.setHtml(text);
                text = document.toPlainText();
            }
            if (text.trimmed().isEmpty() && pixmap.isNull()) {
                continue;
            }
            item[QStringLiteral("kind")] = QStringLiteral("label");
            item[QStringLiteral("text")] = text.simplified();
            QString image;
            if (!pixmap.isNull()) {
                image = images.value(pixmap.cacheKey());
                if (image.isEmpty()) {
                    QByteArray png;
                    QBuffer buffer(&png);
                    buffer.open(QIODevice::WriteOnly);
                    pixmap.save(&buffer, "PNG");
                    image = QStringLiteral("data:image/png;base64,") +
                            QString::fromLatin1(png.toBase64());
                    images.insert(pixmap.cacheKey(), image);
                }
            }
            item[QStringLiteral("image")] = image;
            // Labels that answer clicks (the room's state).
            item[QStringLiteral("clickable")] =
                widget->metaObject()->indexOfSignal("clicked()") >= 0;
        } else {
            continue;
        }
        // The message on the left (the one widget that stretches); the rest go right.
        item[QStringLiteral("left")] = widget == shown.front() && widget->width() >= bar->width() / 4;
        widgets.append(widget);
        next.append(item);
    }
    const QString next_message = bar->currentMessage();
    if (next != items || next_message != message) {
        items = next;
        message = next_message;
        emit changed();
    }
}

void QuickStatusBar::click(int id) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    // The widget now: the list can change before the call runs.
    QTimer::singleShot(0, this, [=, this, target = QPointer<QWidget>(Widget(id))] {
        QWidget* const widget = target.data();
        if (widget == nullptr) {
            return;
        }
        if (auto* const button = qobject_cast<QAbstractButton*>(widget)) {
            button->click();
        } else if (widget->metaObject()->indexOfSignal("clicked()") >= 0) {
            QMetaObject::invokeMethod(widget, "clicked");
        }
        QTimer::singleShot(0, this, &QuickStatusBar::Read);
    });
}

void QuickStatusBar::menu(int id) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    // The widget now: the list can change before the call runs.
    QTimer::singleShot(0, this, [=, this, target = QPointer<QWidget>(Widget(id))] {
        QWidget* const widget = target.data();
        if (widget == nullptr) {
            return;
        }
        // As a right click on the widget underneath: its own menu (Qt::CustomContextMenu) opens.
        const QPoint local(widget->width() / 2, widget->height() / 2);
        QContextMenuEvent event(QContextMenuEvent::Mouse, local, widget->mapToGlobal(local));
        QCoreApplication::sendEvent(widget, &event);
        QTimer::singleShot(0, this, &QuickStatusBar::Read);
    });
}

void QuickStatusBar::wheel(int id, int delta) {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    // The widget now: the list can change before the call runs.
    QTimer::singleShot(0, this, [=, this, target = QPointer<QWidget>(Widget(id))] {
        QWidget* const widget = target.data();
        if (widget == nullptr) {
            return;
        }
        const QPointF local(widget->width() / 2.0, widget->height() / 2.0);
        QWheelEvent event(local, widget->mapToGlobal(local), QPoint(), QPoint(0, delta), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(widget, &event);
        QTimer::singleShot(0, this, &QuickStatusBar::Read);
    });
}

void QuickStatusBar::tip(const QString& text, qreal x, qreal y) {
    if (text.isEmpty() || view == nullptr) {
        QToolTip::hideText();
        return;
    }
    QToolTip::showText(view->mapToGlobal(QPoint(static_cast<int>(x), static_cast<int>(y))), text,
                       view);
}

} // namespace FritchiiUi
