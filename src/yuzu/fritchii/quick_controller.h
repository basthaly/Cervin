// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <vector>

#include <QObject>
#include <QPointer>
#include <QVariant>

class ConfigureInputPlayer;
class QPushButton;
class QQuickWidget;
class QTimer;
class QWidget;

namespace FritchiiUi {

/// Cervin (owner 2026-12-06: "refais la manette"): one player's controls drawn in Qt Quick
/// (qml/ControllerView.qml). The classic player page stays underneath, visible but covered, as
/// the source of truth: a click here clicks its button, so mapping (it grabs the keyboard and the
/// mouse while it waits), the right-click menus, profiles, sticks and motion work as before. Its
/// live controller preview is lifted above the view, where the page leaves room for it.
class QuickControllerBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(int player READ Player CONSTANT)
    Q_PROPERTY(QVariantMap state READ State NOTIFY changed)

public:
    struct Hooks {
        std::function<void()> save;   ///< apply, write, close
        std::function<void()> cancel; ///< close without saving
    };

    QuickControllerBridge(QObject* parent, ConfigureInputPlayer* engine, int player, Hooks hooks);
    ~QuickControllerBridge() override;

    /// The view, or null when it could not load (the classic page is shown then).
    [[nodiscard]] QQuickWidget* MakeView(QWidget* parent);
    /// The live preview widget, placed where the view asks for it.
    void SetPreview(QWidget* preview);

    [[nodiscard]] int Player() const { return player; }
    [[nodiscard]] QVariantMap State() const { return state; }

    Q_INVOKABLE void map(int id);
    Q_INVOKABLE void menu(int id);
    Q_INVOKABLE void setConnected(bool connected);
    Q_INVOKABLE void setType(int index);
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void setDevice(int index);
    Q_INVOKABLE void setProfile(int index);
    Q_INVOKABLE void newProfile();
    Q_INVOKABLE void saveProfile();
    Q_INVOKABLE void deleteProfile();
    Q_INVOKABLE void setStickValue(int stick, int what, int value);
    Q_INVOKABLE void mousePanning();
    Q_INVOKABLE void defaults();
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void save();
    Q_INVOKABLE void cancel();
    /// Where the preview goes, in the view's coordinates (empty: hidden).
    Q_INVOKABLE void setPreviewRect(qreal x, qreal y, qreal width, qreal height);

signals:
    void changed();

private:
    struct Spot {
        QPushButton* button;
        QString label;
    };

    void Refresh();
    /// After the QML handler that asked has returned (a menu or dialog opened by the classic
    /// page runs its own event loop).
    void Later(std::function<void()> action);

    QPointer<ConfigureInputPlayer> engine;
    int player;
    Hooks hooks;
    std::vector<Spot> spots;                   ///< by id
    std::vector<std::pair<QString, std::vector<int>>> groups; ///< title, spot ids
    QPointer<QWidget> preview;
    QPointer<QQuickWidget> view;
    QTimer* timer = nullptr;
    QVariantMap state;
};

} // namespace FritchiiUi
