// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// The rail on the left (owner 2026-11-30): Home, Multiplayer, Settings on top, the menus at the
// bottom. `rail` is the C++ side (FritchiiUi::QuickRailBridge): the buttons and which one is lit.
Rectangle {
    color: Theme.rail

    component RailButton: Rectangle {
        id: button
        property var item
        width: 48
        height: 48
        radius: 14
        color: item.checked ? Theme.accentSoft : (hover.hovered ? "#1b1b20" : "transparent")
        border.color: item.checked ? Theme.accentLine : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fast } }

        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: rail.click(button.item.index) }

        Icon {
            anchors.centerIn: parent
            d: Theme.icons[button.item.icon] || ""
            size: 22
            color: button.item.checked ? Theme.accentText : (hover.hovered ? Theme.text : Theme.textMuted)
        }
        // The name beside the button after a moment (a Qt tooltip: the rail is too narrow for
        // one of its own).
        Timer {
            id: tipTimer
            interval: 500
            onTriggered: {
                const p = button.mapToItem(null, button.width + 6, button.height / 2 - 12)
                rail.tip(button.item.tip, p.x, p.y)
            }
        }
        Connections {
            target: hover
            function onHoveredChanged() {
                if (hover.hovered) {
                    tipTimer.restart()
                } else {
                    tipTimer.stop()
                    rail.tip("", 0, 0)
                }
            }
        }
    }

    Column {
        anchors.top: parent.top
        anchors.topMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 8
        Repeater {
            model: rail.items.filter(i => !i.bottom)
            delegate: RailButton {
                required property var modelData
                item: modelData
            }
        }
    }

    Column {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 8
        Repeater {
            model: rail.items.filter(i => i.bottom)
            delegate: RailButton {
                required property var modelData
                item: modelData
            }
        }
    }
}
