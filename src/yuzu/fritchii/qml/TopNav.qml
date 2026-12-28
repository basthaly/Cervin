// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The bar on top (owner 2026-12-27, a column of icons on the left before): the pages by name on
// the left, the classic menus' button on the right; what a page adds (`extra`) comes before it.
// `rail` is the C++ side (FritchiiUi::QuickRailBridge): the buttons and which one is lit.
Item {
    id: nav
    default property alias extra: extras.data
    readonly property real side: Math.max(18, Math.min(64, width * 0.034))

    implicitHeight: 68

    Row {
        x: nav.side
        height: parent.height
        spacing: Math.max(16, Math.min(28, nav.width * 0.016))
        Repeater {
            model: rail.items.filter(i => !i.bottom)
            delegate: Item {
                id: entry
                required property var modelData
                width: label.implicitWidth
                height: nav.height
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData.tip
                Text {
                    id: label
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.modelData.tip
                    color: entry.modelData.checked || area.containsMouse ? Theme.text : Theme.textSoft
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                }
                Rectangle {
                    visible: entry.modelData.checked
                    y: parent.height / 2 + 17
                    width: parent.width
                    height: 2
                    color: Theme.text
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    anchors.margins: -6
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rail.click(entry.modelData.index)
                }
            }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: nav.side - 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        Row {
            id: extras
            spacing: 8
        }
        Repeater {
            model: rail.items.filter(i => i.bottom)
            delegate: Rectangle {
                id: menuButton
                required property var modelData
                width: 44
                height: 44
                radius: 12
                color: menuArea.containsMouse ? "#1fffffff" : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.tip
                Icon {
                    anchors.centerIn: parent
                    d: Theme.icons.menu
                    size: 20
                    color: Theme.text
                }
                MouseArea {
                    id: menuArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rail.click(menuButton.modelData.index)
                }
            }
        }
    }
}
