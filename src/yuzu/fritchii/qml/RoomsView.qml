// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The public rooms as cards (owner 2026-11-30, the mockup). `lobby` is the C++ side
// (FritchiiUi::QuickRoomsBridge).
Rectangle {
    id: view
    color: "#111113"

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: column.implicitHeight + 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: column
            width: flick.width - 4
            spacing: 14

            Text {
                text: qsTr("%n room(s)", "", lobby.rooms.length)
                color: Theme.textFaint
                font.pixelSize: 13
            }
            Text {
                visible: lobby.rooms.length === 0
                text: qsTr("No room matches: change the search or the filters, or refresh.")
                color: Theme.textFaint
                font.pixelSize: 14
                topPadding: 10
            }
            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor((column.width + 14) / 344))
                columnSpacing: 14
                rowSpacing: 14
                Repeater {
                    model: lobby.rooms
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 132
                        radius: 16
                        color: hover.hovered ? "#18181d" : Theme.surface
                        border.color: hover.hovered ? Theme.lineStrong : Theme.line
                        Behavior on color { ColorAnimation { duration: Theme.fast } }
                        HoverHandler { id: hover }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 14
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Rectangle {
                                    implicitWidth: 44
                                    implicitHeight: 44
                                    radius: 10
                                    color: Theme.raised
                                    clip: true
                                    Image {
                                        anchors.fill: parent
                                        source: card.modelData.icon
                                        visible: card.modelData.icon !== ""
                                        smooth: true
                                        mipmap: true
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    RowLayout {
                                        spacing: 6
                                        Layout.fillWidth: true
                                        Text {
                                            Layout.fillWidth: true
                                            text: card.modelData.name
                                            color: Theme.text
                                            font.pixelSize: 15
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                        Icon {
                                            visible: card.modelData.locked
                                            d: Theme.icons.lock
                                            color: Theme.textFaint
                                            size: 14
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: card.modelData.game + (card.modelData.host !== "" ? "  ·  " + qsTr("by %1").arg(card.modelData.host) : "")
                                        color: Theme.textFaint
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: qsTr("%1 / %2 players").arg(card.modelData.players).arg(card.modelData.slots)
                                              + (card.modelData.full ? "  ·  " + qsTr("full") : "")
                                        color: Theme.textSoft
                                        font.pixelSize: 12
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: 6
                                        radius: 3
                                        color: "#26262c"
                                        Rectangle {
                                            height: parent.height
                                            radius: 3
                                            width: card.modelData.slots > 0 ? parent.width * Math.min(1, card.modelData.players / card.modelData.slots) : 0
                                            color: card.modelData.full ? "#55555f" : Theme.accent
                                        }
                                    }
                                }
                                PrimaryButton {
                                    visible: !card.modelData.full
                                    text: qsTr("Join")
                                    onClicked: lobby.join(card.modelData.row)
                                }
                                GhostButton {
                                    visible: card.modelData.full
                                    text: qsTr("Full")
                                    enabled: false
                                    opacity: 0.6
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
