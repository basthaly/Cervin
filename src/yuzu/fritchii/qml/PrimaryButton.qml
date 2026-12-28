// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The main button, white: text, an optional icon, a little press.
Rectangle {
    id: button
    property string text: ""
    property string icon: ""
    property bool big: false
    signal clicked()

    implicitWidth: content.implicitWidth + (big ? 52 : 32)
    implicitHeight: big ? 50 : 40
    radius: big ? 14 : 11
    color: area.pressed ? "#cfd2d6" : area.containsMouse ? Theme.accentHover : Theme.accent
    scale: area.pressed ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Behavior on scale { NumberAnimation { duration: 90 } }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 9
        Icon {
            visible: button.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            d: button.icon !== "" ? Theme.icons[button.icon] : ""
            fill: button.icon === "play" ? Theme.accentInk : "transparent"
            color: Theme.accentInk
            size: button.big ? 18 : 16
        }
        Text {
            text: button.text
            color: Theme.accentInk
            font.pixelSize: button.big ? 16 : 14
            font.weight: Font.Bold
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
