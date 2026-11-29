// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A library cover (the game's icon): lifts and lights up under the mouse. A click opens the game's
// page, a right click its menu.
Item {
    id: card
    property string name: ""
    property url cover
    property string meta: ""
    property bool selected: false
    signal clicked()
    signal menuRequested()

    width: 186
    height: 186 + 56

    Rectangle {
        x: frame.x + 6
        y: frame.y + 14
        width: frame.width - 12
        height: frame.height - 10
        radius: 18
        color: "#000000"
        opacity: area.containsMouse ? 0.45 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
    }
    Rectangle {
        id: frame
        width: 186
        height: 186
        y: area.containsMouse ? -6 : 0
        radius: 18
        color: Theme.raised
        Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Image {
            anchors.fill: parent
            anchors.margins: 3
            source: card.cover
            sourceSize: Qt.size(372, 372)
            fillMode: Image.PreserveAspectCrop
            smooth: true
            mipmap: true
            // The provider gives the cover with its corners already rounded.
        }
        Rectangle {
            anchors.fill: parent
            radius: 18
            color: "transparent"
            border.width: 3
            border.color: area.containsMouse || card.selected ? Theme.accent : Theme.ground
            Behavior on border.color { ColorAnimation { duration: 180 } }
        }
    }
    Column {
        y: frame.height + 12
        spacing: 3
        width: card.width
        Text {
            width: parent.width
            text: card.name
            color: Theme.text
            font.pixelSize: 14
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            text: card.meta
            color: Theme.textFaint
            font.pixelSize: 12
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                card.menuRequested()
            } else {
                card.clicked()
            }
        }
    }
}
