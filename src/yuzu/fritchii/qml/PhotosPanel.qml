// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A game's photos (owner 2026-12-27): its cover, its background and an album to choose from. It
// slides in from the right, so the background changes in view. `home` is the C++ side.
Rectangle {
    id: panel
    property bool open: false
    property string picked: ""   // the album's photo with its actions shown
    readonly property var game: home.hero
    readonly property var album: game.album || []
    signal closed()
    // While the slider moves: the background follows it, written once it is let go.
    readonly property bool sliding: slider.pressed || slider.sent
    readonly property real slide: slider.value

    onOpenChanged: picked = ""
    onGameChanged: slider.sent = false
    color: Theme.surface
    property real away: open ? 0 : 1
    visible: away < 1
    x: parent.width - width * (1 - away)
    Behavior on away { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

    component Link: Text {
        id: link
        signal clicked()
        color: linkArea.containsMouse ? Theme.text : Theme.textSoft
        font.pixelSize: 14
        font.underline: linkArea.containsMouse
        Accessible.role: Accessible.Button
        Accessible.name: text
        MouseArea {
            id: linkArea
            anchors.fill: parent
            anchors.margins: -7
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: link.clicked()
        }
    }

    MouseArea { anchors.fill: parent } // nothing behind it takes its clicks
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: (event) => { event.accept(); home.dropPhotos(panel.game.path, "album", event.urls.map((url) => url.toString())) }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + 48
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: column
            x: 24
            y: 20
            width: panel.width - 48
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Column {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("Photos")
                        color: Theme.text
                        font.pixelSize: 21
                        font.weight: Font.Medium
                    }
                    Text {
                        width: parent.width
                        text: panel.game.title || ""
                        color: Theme.textSoft
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                }
                Rectangle {
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 44
                    radius: 12
                    color: closeArea.containsMouse ? Theme.raised : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close")
                    Icon { anchors.centerIn: parent; d: Theme.icons.close; size: 18; color: Theme.text }
                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panel.closed()
                    }
                }
            }

            RowLayout {
                Layout.topMargin: 16
                Layout.fillWidth: true
                spacing: 14
                Column {
                    Layout.alignment: Qt.AlignTop
                    spacing: 9
                    Image {
                        width: 128
                        height: 128
                        source: panel.game.cover || ""
                        sourceSize: Qt.size(256, 256)
                        mipmap: true
                    }
                    Text { text: qsTr("Cover"); color: Theme.text; font.pixelSize: 15 }
                    Row {
                        spacing: 14
                        Link { text: qsTr("Change"); onClicked: home.pickPhotos("cover") }
                        Link {
                            visible: panel.game.ownCover === true
                            text: qsTr("Reset")
                            onClicked: home.usePhoto("", "cover")
                        }
                    }
                }
                Column {
                    Layout.alignment: Qt.AlignTop
                    Layout.fillWidth: true
                    spacing: 9
                    Backdrop {
                        width: parent.width
                        height: 128
                        maxWidth: 640
                        source: panel.game.background || ""
                        position: panel.sliding ? panel.slide : (panel.game.position || 0)
                    }
                    Text { text: qsTr("Background"); color: Theme.text; font.pixelSize: 15 }
                    Row {
                        spacing: 14
                        Link { text: qsTr("Change"); onClicked: home.pickPhotos("background") }
                        Link {
                            visible: panel.game.photo === true || panel.game.common === true
                            text: qsTr("Reset")
                            onClicked: home.usePhoto("", "background")
                        }
                    }
                }
            }

            RowLayout {
                Layout.topMargin: 18
                Layout.fillWidth: true
                visible: panel.game.photo === true
                spacing: 14
                Text { text: qsTr("Framing"); color: Theme.textSoft; font.pixelSize: 15 }
                Slider {
                    id: slider
                    Layout.fillWidth: true
                    implicitHeight: 36
                    from: 0
                    to: 100
                    Accessible.name: qsTr("Framing")
                    property bool sent: false
                    readonly property real wanted: panel.game.position || 0
                    onWantedChanged: if (!pressed) value = wanted
                    Component.onCompleted: value = wanted
                    onPressedChanged: {
                        if (!pressed) {
                            sent = true
                            home.setPosition(Math.round(value))
                        }
                    }
                    background: Rectangle {
                        y: (slider.height - height) / 2
                        width: slider.width
                        height: 4
                        radius: 2
                        color: Theme.lineStrong
                        Rectangle {
                            width: slider.visualPosition * parent.width
                            height: 4
                            radius: 2
                            color: Theme.text
                        }
                    }
                    handle: Rectangle {
                        x: slider.visualPosition * (slider.width - width)
                        y: (slider.height - height) / 2
                        width: 18
                        height: 18
                        radius: 9
                        color: "#ffffff"
                    }
                }
            }
            RowLayout {
                Layout.topMargin: 12
                Layout.fillWidth: true
                spacing: 14
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Keep this background for every game")
                    color: Theme.textSoft
                    font.pixelSize: 15
                    wrapMode: Text.WordWrap
                }
                Toggle {
                    checked: panel.game.common === true
                    onToggled: (on) => {
                        home.setCommon(on)
                        checked = Qt.binding(() => panel.game.common === true)
                    }
                }
            }

            Text {
                Layout.topMargin: 26
                Layout.bottomMargin: 10
                text: qsTr("Album")
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.Medium
            }
            Grid {
                id: grid
                Layout.fillWidth: true
                readonly property real cell: (column.width - 16) / 3
                columns: 3
                spacing: 8
                Repeater {
                    model: panel.album
                    delegate: Item {
                        id: photo
                        required property var modelData
                        readonly property bool on: panel.picked === modelData.name
                        width: grid.cell
                        height: width * 0.75
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Photo")
                        Backdrop {
                            anchors.fill: parent
                            anchors.margins: photo.on ? 5 : 0
                            maxWidth: 320
                            source: photo.modelData.url
                        }
                        Rectangle {
                            visible: photo.on
                            anchors.fill: parent
                            radius: 4
                            color: "transparent"
                            border.width: 2
                            border.color: "#ffffff"
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: panel.picked = photo.on ? "" : photo.modelData.name
                        }
                    }
                }
                Rectangle {
                    width: grid.cell
                    height: width * 0.75
                    color: addArea.containsMouse ? Theme.lineStrong : Theme.raised
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Add photos")
                    Icon { anchors.centerIn: parent; d: Theme.icons.plus; size: 20; color: Theme.textSoft }
                    MouseArea {
                        id: addArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: home.pickPhotos("album")
                    }
                }
            }
            Flow {
                Layout.topMargin: 16
                Layout.fillWidth: true
                visible: panel.picked !== ""
                spacing: 18
                Link { text: qsTr("Use as background"); onClicked: home.usePhoto(panel.picked, "background") }
                Link { text: qsTr("Use as cover"); onClicked: home.usePhoto(panel.picked, "cover") }
                Link {
                    text: qsTr("Remove")
                    onClicked: {
                        const name = panel.picked
                        panel.picked = ""
                        home.removePhoto(name)
                    }
                }
            }
            Text {
                Layout.topMargin: 18
                Layout.fillWidth: true
                text: qsTr("You can also drop a picture on a cover or on the background. Cervin keeps a copy: your own files are not touched.")
                color: Theme.textFaint
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }
    }
}
