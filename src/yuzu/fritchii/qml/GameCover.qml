// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A game of the library: its cover with the name under it, or a row of the list (`row`). A click
// chooses it, a double click plays it, a right click opens its menu; a picture dropped on it
// becomes its cover.
Item {
    id: card
    property string name: ""
    property string artTitle: ""      // written on a drawn cover: the game has no picture
    property url cover
    property string meta: ""
    property bool selected: false
    property bool row: false
    signal clicked()
    signal doubleClicked()
    signal menuRequested()
    signal dropped(var urls)

    implicitHeight: row ? 70 : width + 58
    height: implicitHeight
    Accessible.role: Accessible.Button
    Accessible.name: name

    Rectangle {
        visible: card.row
        anchors.fill: parent
        radius: 14
        color: card.selected || area.containsMouse ? Theme.surface : "transparent"
    }
    Rectangle {
        visible: !card.row && card.selected
        x: -5
        y: art.y - 5
        width: art.width + 10
        height: art.height + 10
        radius: 21
        color: "transparent"
        border.width: 2
        border.color: "#ffffff"
    }
    // The provider gives the cover with its corners already rounded.
    Image {
        id: art
        x: card.row ? 12 : 0
        y: card.row ? 9 : area.containsMouse ? -3 : 0
        width: card.row ? 52 : card.width
        height: width
        source: card.cover
        sourceSize: Qt.size(428, 428)
        smooth: true
        mipmap: true
        Behavior on y { enabled: !card.row; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Text {
            visible: !card.row && card.artTitle !== ""
            x: 14
            y: 12
            width: parent.width - 28
            text: card.artTitle
            color: "#ffffff"
            font.pixelSize: Math.max(15, Math.min(20, card.width * 0.095))
            font.weight: Font.Medium
            font.letterSpacing: -0.3
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            style: Text.Raised
            styleColor: "#50000000"
        }
    }
    Text {
        id: nameText
        x: card.row ? 80 : 0
        y: card.row ? (card.height - height) / 2 : card.width + 12
        width: card.row ? card.width - 110 - metaText.implicitWidth : card.width
        text: card.name
        color: Theme.text
        font.pixelSize: 15
        font.weight: Font.Medium
        elide: Text.ElideRight
    }
    Text {
        id: metaText
        x: card.row ? card.width - implicitWidth - 14 : 0
        y: card.row ? (card.height - height) / 2 : nameText.y + nameText.height + 3
        width: card.row ? implicitWidth : card.width
        text: card.meta
        color: Theme.textFaint
        font.pixelSize: 13
        elide: Text.ElideRight
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: (mouse) => mouse.button === Qt.RightButton ? card.menuRequested() : card.clicked()
        onDoubleClicked: (mouse) => { if (mouse.button === Qt.LeftButton) card.doubleClicked() }
    }
    DropArea {
        id: drop
        anchors.fill: art
        keys: ["text/uri-list"]
        onDropped: (event) => { event.accept(); card.dropped(event.urls.map((url) => url.toString())) }
    }
    Rectangle {
        visible: drop.containsDrag
        anchors.fill: art
        radius: 16
        color: "#c00c0d0f"
        border.width: 2
        border.color: "#ffffff"
        Text {
            anchors.centerIn: parent
            width: parent.width - 20
            visible: !card.row
            text: qsTr("Change the cover")
            color: "#ffffff"
            font.pixelSize: 15
            font.weight: Font.Medium
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
    }
}
