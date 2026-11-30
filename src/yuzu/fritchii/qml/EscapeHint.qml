// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// "Esc: menu" for a few seconds at the bottom of the game when it starts (owner 2026-11-30:
// the top strip is gone, Escape has to be shown at least once).
Rectangle {
    implicitWidth: row.implicitWidth + 28
    implicitHeight: 44
    radius: 22
    color: "#e6141418"
    border.color: Theme.lineStrong

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 10
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: key.implicitWidth + 16
            height: 26
            radius: 7
            color: Theme.accentSoft
            border.color: Theme.accentLine
            Text {
                id: key
                anchors.centerIn: parent
                text: qsTr("Esc")
                color: Theme.accentText
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Menu: pause, screenshot, multiplayer, quit")
            color: Theme.textSoft
            font.pixelSize: 14
        }
    }
}
