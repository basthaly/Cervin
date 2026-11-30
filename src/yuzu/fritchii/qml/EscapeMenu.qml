// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// The menu Escape opens over the game (owner 2026-11-29 / 2026-11-30). `menu` is the C++ side
// (FritchiiUi::QuickMenu): the game, the entries, the frame rate. It never pauses the game by
// itself: Pause is one of its entries.
Rectangle {
    id: root
    color: "#99080810"
    focus: true
    property int selected: 0

    Connections {
        target: menu
        function onChanged() {
            if (root.selected >= menu.entries.length)
                root.selected = 0
        }
    }

    Keys.onEscapePressed: menu.resume()
    Keys.onUpPressed: selected = (selected - 1 + menu.entries.length) % menu.entries.length
    Keys.onDownPressed: selected = (selected + 1) % menu.entries.length
    Keys.onReturnPressed: menu.activate(menu.entries[selected].id)
    Keys.onEnterPressed: menu.activate(menu.entries[selected].id)

    // A click beside the menu goes back to the game.
    MouseArea {
        anchors.fill: parent
        onClicked: menu.resume()
    }

    // One entry of the menu.
    component EntryRow: Rectangle {
        id: item
        property var modelData
        property int index
        readonly property bool primary: modelData.kind === "primary"
        readonly property bool danger: modelData.kind === "danger"
        readonly property bool lit: index === root.selected || hover.hovered
        Layout.fillWidth: true
        implicitHeight: 52
        radius: 12
        color: primary ? (lit ? Theme.accentHover : Theme.accent)
             : danger ? (lit ? "#3a1c1f" : "#2a1517")
             : (lit ? "#22222a" : "transparent")
        border.color: danger ? "#4a2328" : "transparent"
        HoverHandler {
            id: hover
            cursorShape: Qt.PointingHandCursor
            onHoveredChanged: if (hovered) root.selected = item.index
        }
        TapHandler { onTapped: menu.activate(item.modelData.id) }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 9
            anchors.rightMargin: 14
            spacing: 14
            Rectangle {
                implicitWidth: 34
                implicitHeight: 34
                radius: 10
                color: item.primary ? "#26ffffff" : item.danger ? "#3d1f23" : "#1e1e25"
                Icon {
                    anchors.centerIn: parent
                    d: Theme.icons[item.modelData.icon] || ""
                    size: 17
                    color: item.primary ? Theme.accentInk : item.danger ? Theme.danger : Theme.text
                    fill: item.modelData.icon === "play" ? (item.primary ? Theme.accentInk : Theme.text) : "transparent"
                }
            }
            Text {
                Layout.fillWidth: true
                text: item.modelData.text
                color: item.primary ? Theme.accentInk : item.danger ? Theme.danger : Theme.text
                font.pixelSize: 15
                font.weight: item.primary ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }
            Rectangle {
                visible: item.modelData.hint.length > 0
                implicitWidth: hintText.implicitWidth + 14
                implicitHeight: 24
                radius: 7
                color: item.primary ? "#1f000000" : "#1b1b21"
                border.color: item.primary ? "transparent" : Theme.line
                Text {
                    id: hintText
                    anchors.centerIn: parent
                    text: item.modelData.hint
                    color: item.primary ? Theme.accentInk : Theme.textFaint
                    font.pixelSize: 12
                }
            }
        }
    }

    // The menu, left.
    Rectangle {
        id: panel
        x: 24
        y: 24
        width: 380
        height: parent.height - 48
        radius: 20
        color: "#f2141418"
        border.color: Theme.lineStrong
        MouseArea { anchors.fill: parent } // clicks on the panel keep the menu

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            anchors.topMargin: 20
            spacing: 4

            // The game.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.bottomMargin: 14
                spacing: 12
                Image {
                    source: menu.gameIcon
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 44
                    sourceSize: Qt.size(88, 88)
                    smooth: true
                    mipmap: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: menu.gameName
                        color: Theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        implicitWidth: stateRow.implicitWidth + 16
                        implicitHeight: 22
                        radius: 11
                        color: menu.running ? Theme.goodSoft : "#2a2414"
                        Row {
                            id: stateRow
                            anchors.centerIn: parent
                            spacing: 6
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 6
                                height: 6
                                radius: 3
                                color: menu.running ? Theme.good : Theme.warn
                            }
                            Text {
                                text: menu.running ? qsTr("Running") : qsTr("Paused")
                                color: menu.running ? Theme.good : Theme.warn
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }

            Repeater {
                model: menu.entries.filter(e => e.kind !== "danger")
                delegate: EntryRow {
                    required modelData
                    required index
                    Layout.fillWidth: true
                }
            }
            // Quit sits at the bottom, away from the rest.
            Item { Layout.fillHeight: true }
            Repeater {
                model: menu.entries.filter(e => e.kind === "danger")
                delegate: EntryRow {
                    required modelData
                    index: menu.entries.length - 1
                    Layout.fillWidth: true
                }
            }
        }
    }

    // How the game runs, right.
    Rectangle {
        visible: menu.hasPerf
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 24
        width: 300
        height: perfColumn.implicitHeight + 34
        radius: 18
        color: "#f2141418"
        border.color: Theme.lineStrong

        ColumnLayout {
            id: perfColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 18
            anchors.topMargin: 16
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    text: menu.fps
                    color: Theme.text
                    font.pixelSize: 34
                    font.weight: Font.Bold
                }
                Text {
                    Layout.alignment: Qt.AlignBottom
                    bottomPadding: 6
                    text: qsTr("frames/s")
                    color: Theme.textFaint
                    font.pixelSize: 13
                }
                Item { Layout.fillWidth: true }
                Rectangle {
                    implicitWidth: steadyText.implicitWidth + 16
                    implicitHeight: 24
                    radius: 12
                    color: menu.steady ? Theme.goodSoft : "#2a2414"
                    Text {
                        id: steadyText
                        anchors.centerIn: parent
                        text: menu.steady ? qsTr("Steady") : qsTr("Uneven")
                        color: menu.steady ? Theme.good : Theme.warn
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
            // The last frame rates as bars; a slow one in amber.
            Item {
                id: bars
                Layout.fillWidth: true
                implicitHeight: 44
                readonly property real gap: 3
                readonly property real barWidth: (width - gap * 39) / 40
                readonly property real peak: Math.max(60, Math.max.apply(null, menu.samples.length > 0 ? menu.samples : [0]))
                Repeater {
                    model: menu.samples
                    delegate: Rectangle {
                        required property real modelData
                        required property int index
                        readonly property int fromRight: menu.samples.length - 1 - index
                        x: bars.width - bars.barWidth - fromRight * (bars.barWidth + bars.gap)
                        width: bars.barWidth
                        height: Math.max(2, modelData / bars.peak * bars.height)
                        y: bars.height - height
                        radius: 2
                        color: modelData < 50 ? Theme.warn : "#4b4b57"
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: qsTr("Frame"); color: Theme.textFaint; font.pixelSize: 12 }
                    Text { text: menu.frameTime; color: Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: qsTr("Speed"); color: Theme.textFaint; font.pixelSize: 12 }
                    Text { text: menu.speed; color: Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                }
            }
        }
    }

    // The keys, bottom right.
    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 24
        width: keysText.implicitWidth + 24
        height: 32
        radius: 10
        color: "#cc141418"
        Text {
            id: keysText
            anchors.centerIn: parent
            text: menu.keys
            color: Theme.textMuted
            font.pixelSize: 13
        }
    }
}
