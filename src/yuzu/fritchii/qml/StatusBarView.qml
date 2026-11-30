// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// The status bar under the game (owner 2026-11-30). `status` is the C++ side
// (FritchiiUi::QuickStatusBar): what the classic labels and buttons show, in their order.
Rectangle {
    color: "#0c0c0f"

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.line
    }

    component Chip: Rectangle {
        id: chip
        property var item
        readonly property bool button: item.kind === "button"
        readonly property bool active: button || item.clickable
        implicitWidth: content.implicitWidth + (button || item.alert ? 16 : 8)
        implicitHeight: 22
        radius: 6
        opacity: item.enabled === false ? 0.45 : 1
        color: item.alert ? "#5a1d24"
             : item.checked ? Theme.accentSoft
             : (active && hover.hovered ? Theme.raised : (button ? "#16161b" : "transparent"))
        border.color: item.checked ? Theme.accentLine : (button ? Theme.line : "transparent")

        HoverHandler {
            id: hover
            cursorShape: chip.active ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onTapped: status.click(chip.item.id)
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: status.menu(chip.item.id)
        }
        WheelHandler {
            onWheel: (event) => status.wheel(chip.item.id, event.angleDelta.y)
        }

        Row {
            id: content
            anchors.centerIn: parent
            spacing: 6
            Image {
                visible: (chip.item.image || "").length > 0
                source: chip.item.image || ""
                width: 14
                height: 14
                anchors.verticalCenter: parent.verticalCenter
                smooth: true
            }
            Text {
                visible: chip.item.text.length > 0
                anchors.verticalCenter: parent.verticalCenter
                text: chip.item.text
                color: chip.item.alert ? "#ffd7dc"
                     : chip.item.checked ? Theme.accentText
                     : (chip.button ? Theme.textSoft : Theme.textMuted)
                font.pixelSize: 12
                font.weight: chip.button ? Font.DemiBold : Font.Normal
                font.letterSpacing: chip.button ? 0.3 : 0
            }
        }

        // The widget's own tooltip, as the classic bar showed it.
        Timer {
            id: tipTimer
            interval: 600
            onTriggered: {
                const p = chip.mapToItem(null, 0, -30)
                status.tip(chip.item.tip, p.x, p.y)
            }
        }
        Connections {
            target: hover
            function onHoveredChanged() {
                if (hover.hovered && chip.item.tip.length > 0) {
                    tipTimer.restart()
                } else {
                    tipTimer.stop()
                    status.tip("", 0, 0)
                }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        anchors.topMargin: 1
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: {
                const left = status.items.filter(i => i.left)
                return status.message.length > 0 ? status.message
                     : (left.length > 0 ? left[0].text : "")
            }
            color: Theme.textMuted
            font.pixelSize: 12
            elide: Text.ElideRight
        }
        Repeater {
            model: status.items.filter(i => !i.left)
            delegate: Chip {
                required property var modelData
                item: modelData
            }
        }
    }
}
