// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A quiet button on a raised surface.
Rectangle {
    id: button
    property string text: ""
    property string icon: ""
    property bool big: false
    signal clicked()

    implicitWidth: content.implicitWidth + (big ? 40 : 30)
    implicitHeight: big ? 50 : 40
    radius: big ? 14 : 11
    color: area.pressed ? "#2a2a31" : area.containsMouse ? "#25252c" : Theme.raised
    border.color: Theme.line
    scale: area.pressed ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Behavior on scale { NumberAnimation { duration: 90 } }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 8
        Icon {
            visible: button.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            d: button.icon !== "" ? Theme.icons[button.icon] : ""
            color: Theme.text
            size: 16
        }
        Text {
            text: button.text
            color: Theme.text
            font.pixelSize: button.big ? 15 : 14
            font.weight: Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: button.clicked()
    }
}
