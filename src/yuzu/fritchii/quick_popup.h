// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <QPointer>
#include <QVariant>
#include <QWidget>

class QAction;
class QMenu;
class QQuickWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-11-30): the rail's Help and Menu buttons open this panel in Qt Quick
/// (qml/MenuPopup.qml) in place of the classic drop-down menus. It shows the actions of the
/// classic menus, which stay the source: each entry triggers the menu's own action. With several
/// menus, their names go left and the hovered one's actions right; a submenu opens in place.
class QuickMenuPopup : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QVariantList sections READ Sections NOTIFY changed)
    Q_PROPERTY(int current READ Current NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ Entries NOTIFY changed)
    Q_PROPERTY(QString trail READ Trail NOTIFY changed)
    Q_PROPERTY(QString title READ Title NOTIFY changed)

public:
    QuickMenuPopup(QWidget* parent, QList<QMenu*> menus);
    ~QuickMenuPopup() override;

    /// One menu of its own (made for this popup, deleted with the next one), under `title`.
    void SetMenu(QMenu* menu, const QString& title);
    /// Opens with its top left corner at `at` (moved in to stay on screen).
    bool PopupAt(const QPoint& at);

    /// Opens right of `anchor`: its top level with the anchor's top, or its bottom with the
    /// anchor's bottom when `from_bottom`. False when the view could not load.
    bool Popup(QWidget* anchor, bool from_bottom);
    /// Test hook: the panel saved as `file` (menu `section`, `submenu` opened when not empty).
    void SavePreview(int section, const QString& submenu, const QString& file);

    [[nodiscard]] QVariantList Sections() const;
    [[nodiscard]] int Current() const { return current; }
    [[nodiscard]] QVariantList Entries() const { return entries; }
    [[nodiscard]] QString Trail() const;
    [[nodiscard]] QString Title() const;

    Q_INVOKABLE void select(int section);
    Q_INVOKABLE void activate(int id);
    Q_INVOKABLE void back();
    Q_INVOKABLE void dismiss();

signals:
    void changed();

private:
    bool Load();
    void Fill();
    void Place();
    QMenu* Shown() const;

    QList<QPointer<QMenu>> menus;
    QQuickWidget* view = nullptr;
    QPointer<QWidget> anchor;
    bool from_bottom = false;
    QPoint point{-1, -1};
    QMenu* owned = nullptr;
    QString title;
    int current = 0;
    std::vector<QPointer<QMenu>> opened;    ///< submenus opened in place, innermost last
    std::vector<QPointer<QAction>> actions; ///< the entries' actions (an entry's id)
    QVariantList entries;
};

} // namespace FritchiiUi
