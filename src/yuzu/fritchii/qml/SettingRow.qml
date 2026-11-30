// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One setting: its name, what it does, what it costs, and its control on the right.
// "Own to this game" shows when the game overrides it, with a way back to the global value.
Rectangle {
    id: row
    property string title: ""
    property string description: ""
    property string details: ""
    property string gain: ""
    property string cost: ""
    property bool overridden: false
    property bool showOverride: false
    default property alias control: slot.data
    signal reset()

    implicitHeight: layout.implicitHeight + 30
    radius: 12
    color: hover.hovered ? "#18181c" : "transparent"
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    HoverHandler { id: hover }

    RowLayout {
        id: layout
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 24

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            RowLayout {
                spacing: 8
                Text {
                    text: row.title
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Rectangle {
                    visible: row.showOverride && row.overridden
                    radius: 6
                    color: Theme.accentSoft
                    border.color: Theme.accentLine
                    implicitWidth: own.implicitWidth + 16
                    implicitHeight: 22
                    Text {
                        id: own
                        anchors.centerIn: parent
                        text: qsTr("Own to this game")
                        color: Theme.accentText
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
                Rectangle {
                    visible: row.showOverride && !row.overridden
                    radius: 6
                    color: "#1b1b20"
                    implicitWidth: global.implicitWidth + 16
                    implicitHeight: 22
                    Text {
                        id: global
                        anchors.centerIn: parent
                        text: qsTr("As global")
                        color: Theme.textFaint
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                }
            }
            Text {
                text: row.description + (row.details !== "" ? "  …" : "")
                color: Theme.textFaint
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                lineHeight: 1.15
                HoverHandler { id: descriptionHover }
                ToolTip.visible: descriptionHover.hovered && row.details !== ""
                ToolTip.delay: 350
                ToolTip.text: row.details
            }
            Row {
                spacing: 6
                visible: row.gain !== "" || row.cost !== ""
                topPadding: 2
                Rectangle {
                    visible: row.gain !== ""
                    radius: 6
                    color: "#16233a"
                    width: gainText.implicitWidth + 14
                    height: 22
                    Text {
                        id: gainText
                        anchors.centerIn: parent
                        text: "+ " + row.gain
                        color: "#93c5fd"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
                Rectangle {
                    visible: row.cost !== ""
                    radius: 6
                    color: "#2e2410"
                    width: costText.implicitWidth + 14
                    height: 22
                    Text {
                        id: costText
                        anchors.centerIn: parent
                        text: "− " + row.cost
                        color: "#fcd34d"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
        Item {
            id: slot
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: childrenRect.width
            implicitHeight: childrenRect.height
        }
        Rectangle {
            visible: row.showOverride && row.overridden
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: 34
            implicitHeight: 34
            radius: 10
            color: back.containsMouse ? "#25252c" : "transparent"
            Icon {
                anchors.centerIn: parent
                d: Theme.icons.undo
                color: Theme.textMuted
                size: 16
            }
            MouseArea {
                id: back
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: row.reset()
            }
        }
    }
}
