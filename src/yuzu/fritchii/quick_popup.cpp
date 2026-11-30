// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_popup.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QGuiApplication>
#include <QMenu>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWidget>
#include <QScreen>
#include <QTimer>
#include <QUrl>

#include "common/logging.h"

namespace FritchiiUi {
namespace {

/// "&File" as "File" ("&&" stays one "&").
QString Plain(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == QLatin1Char('&')) {
            if (i + 1 < text.size() && text[i + 1] == QLatin1Char('&')) {
                out += QLatin1Char('&');
                ++i;
            }
            continue;
        }
        out += text[i];
    }
    return out;
}

QString IconOf(const QMenu* menu) {
    const QString name = menu->objectName();
    if (name == QStringLiteral("menu_File")) {
        return QStringLiteral("folder");
    }
    if (name == QStringLiteral("menu_Emulation")) {
        return QStringLiteral("play");
    }
    if (name == QStringLiteral("menu_View")) {
        return QStringLiteral("eye");
    }
    if (name == QStringLiteral("menu_Tools")) {
        return QStringLiteral("wrench");
    }
    if (name == QStringLiteral("menu_Multiplayer")) {
        return QStringLiteral("globe");
    }
    return QStringLiteral("help");
}

} // namespace

QuickMenuPopup::QuickMenuPopup(QWidget* parent, QList<QMenu*> menus_)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    for (QMenu* const menu : menus_) {
        menus.append(menu);
    }
    setAttribute(Qt::WA_TranslucentBackground);
}

QuickMenuPopup::~QuickMenuPopup() {
    delete owned;
}

void QuickMenuPopup::SetMenu(QMenu* menu, const QString& title_) {
    hide();
    delete owned;
    owned = menu;
    menus = {menu};
    title = title_;
    current = 0;
    opened.clear();
}

bool QuickMenuPopup::PopupAt(const QPoint& at_) {
    if (!Load()) {
        return false;
    }
    anchor = nullptr;
    point = at_;
    opened.clear();
    Fill();
    Place();
    show();
    activateWindow();
    view->setFocus();
    return true;
}

bool QuickMenuPopup::Load() {
    if (view != nullptr) {
        return true;
    }
    view = new QQuickWidget(this);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(Qt::transparent);
    view->rootContext()->setContextProperty(QStringLiteral("panel"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/MenuPopup.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Menu (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        view = nullptr;
        return false;
    }
    if (QQuickItem* const root = view->rootObject()) {
        connect(root, &QQuickItem::implicitHeightChanged, this, &QuickMenuPopup::Place,
                Qt::QueuedConnection);
        connect(root, &QQuickItem::implicitWidthChanged, this, &QuickMenuPopup::Place,
                Qt::QueuedConnection);
    }
    return true;
}

bool QuickMenuPopup::Popup(QWidget* anchor_, bool from_bottom_) {
    if (!Load()) {
        return false;
    }
    anchor = anchor_;
    from_bottom = from_bottom_;
    point = QPoint(-1, -1);
    opened.clear();
    current = std::clamp(current, 0, (std::max)(0, static_cast<int>(menus.size()) - 1));
    Fill();
    Place();
    show();
    activateWindow();
    view->setFocus();
    return true;
}

void QuickMenuPopup::SavePreview(int section, const QString& submenu, const QString& file) {
    if (!Load()) {
        return;
    }
    current = section;
    opened.clear();
    Fill();
    if (!submenu.isEmpty()) {
        for (int id = 0; id < static_cast<int>(actions.size()); ++id) {
            if (actions[static_cast<size_t>(id)] &&
                Plain(actions[static_cast<size_t>(id)]->text()) == submenu) {
                activate(id);
                break;
            }
        }
    }
    Place();
    show();
    QTimer::singleShot(600, this, [this, file] {
        grab().save(file);
        hide();
    });
}

QMenu* QuickMenuPopup::Shown() const {
    if (!opened.empty()) {
        return opened.back();
    }
    return current >= 0 && current < menus.size() ? menus[current].data() : nullptr;
}

QVariantList QuickMenuPopup::Sections() const {
    QVariantList list;
    if (menus.size() < 2) {
        return list;
    }
    for (const QPointer<QMenu>& menu : menus) {
        if (menu == nullptr) {
            continue;
        }
        QVariantMap section;
        section[QStringLiteral("title")] = Plain(menu->title());
        section[QStringLiteral("icon")] = IconOf(menu);
        list.append(section);
    }
    return list;
}

QString QuickMenuPopup::Title() const {
    if (!title.isEmpty() || menus.isEmpty() || menus.front() == nullptr) {
        return title;
    }
    return Plain(menus.front()->title());
}

QString QuickMenuPopup::Trail() const {
    return opened.empty() || opened.back() == nullptr ? QString{} : Plain(opened.back()->title());
}

void QuickMenuPopup::Fill() {
    actions.clear();
    entries.clear();
    if (QMenu* const menu = Shown()) {
        // Menus that set themselves up when shown (Help's Roll Back) get the chance here.
        emit menu->aboutToShow();
        bool separator_due = false;
        for (QAction* const action : menu->actions()) {
            if (!action->isVisible()) {
                continue;
            }
            if (action->isSeparator()) {
                separator_due = !entries.isEmpty();
                continue;
            }
            if (separator_due) {
                QVariantMap line;
                line[QStringLiteral("kind")] = QStringLiteral("separator");
                entries.append(line);
                separator_due = false;
            }
            QVariantMap entry;
            entry[QStringLiteral("id")] = static_cast<int>(actions.size());
            entry[QStringLiteral("kind")] =
                action->menu() != nullptr ? QStringLiteral("menu") : QStringLiteral("action");
            entry[QStringLiteral("text")] = Plain(action->text());
            entry[QStringLiteral("shortcut")] =
                action->shortcut().toString(QKeySequence::NativeText);
            entry[QStringLiteral("checkable")] = action->isCheckable();
            entry[QStringLiteral("checked")] = action->isChecked();
            entry[QStringLiteral("enabled")] = action->isEnabled();
            actions.emplace_back(action);
            entries.append(entry);
        }
        if (entries.isEmpty()) {
            QVariantMap empty;
            empty[QStringLiteral("kind")] = QStringLiteral("empty");
            empty[QStringLiteral("text")] = tr("Nothing here yet");
            entries.append(empty);
        }
    }
    emit changed();
}

void QuickMenuPopup::Place() {
    if (view == nullptr || view->rootObject() == nullptr) {
        return;
    }
    QQuickItem* const root = view->rootObject();
    const QScreen* const screen =
        anchor != nullptr && anchor->screen() != nullptr ? anchor->screen()
                                                         : QGuiApplication::primaryScreen();
    const QRect avail = screen != nullptr ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    const int width = static_cast<int>(std::ceil(root->implicitWidth()));
    const int height = (std::min)(static_cast<int>(std::ceil(root->implicitHeight())),
                                  avail.height() - 16);
    QPoint at = point.x() >= 0 ? point : pos();
    if (anchor != nullptr) {
        const QPoint corner = anchor->mapToGlobal(QPoint(anchor->width() + 10, 0));
        at = from_bottom ? QPoint(corner.x(), corner.y() + anchor->height() - height) : corner;
    }
    at.setX(std::clamp(at.x(), avail.left() + 8, (std::max)(avail.left() + 8, avail.right() - width - 8)));
    at.setY(std::clamp(at.y(), avail.top() + 8, (std::max)(avail.top() + 8, avail.bottom() - height - 8)));
    setGeometry(QRect(at, QSize(width, height)));
    // No layout: the view follows at once (a layout resized it later, and the panel then showed
    // its first, smaller frame stretched).
    view->setGeometry(0, 0, width, height);
    // And the scene too: the view did not always pass a size change made while it was hidden to
    // the root item, which then drew only its first height.
    root->setSize(QSizeF(width, height));
}

void QuickMenuPopup::select(int section) {
    if (section == current && opened.empty()) {
        return;
    }
    if (section < 0 || section >= menus.size()) {
        return;
    }
    current = section;
    opened.clear();
    Fill();
}

void QuickMenuPopup::activate(int id) {
    if (id < 0 || id >= static_cast<int>(actions.size())) {
        return;
    }
    QAction* const action = actions[static_cast<size_t>(id)];
    if (action == nullptr || !action->isEnabled()) {
        return;
    }
    if (QMenu* const submenu = action->menu()) {
        opened.emplace_back(submenu);
        Fill();
        return;
    }
    // The panel goes first: the action may open a dialog of its own.
    hide();
    QTimer::singleShot(0, action, [action] { action->trigger(); });
}

void QuickMenuPopup::back() {
    if (!opened.empty()) {
        opened.pop_back();
        Fill();
    }
}

void QuickMenuPopup::dismiss() {
    hide();
}

} // namespace FritchiiUi
