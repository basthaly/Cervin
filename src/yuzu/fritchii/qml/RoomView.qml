// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The room's chat and players (owner 2026-11-30, the mockup). `room` is the C++ side
// (FritchiiUi::QuickRoomBridge).
Rectangle {
    id: view
    color: "#111113"

    // Narrow (the panel beside a game): the players go under the chat.
    readonly property bool narrow: width < 720

    GridLayout {
        anchors.fill: parent
        columns: view.narrow ? 1 : 2
        rowSpacing: 12
        columnSpacing: 16

        // The chat.
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 16
            color: Theme.surface
            border.color: Theme.line
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 8
                    Text {
                        text: qsTr("Chat")
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.line
                }
                ListView {
                    id: list
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 14
                    topMargin: 16
                    bottomMargin: 16
                    leftMargin: 16
                    rightMargin: 16
                    model: room.messages
                    onCountChanged: positionViewAtEnd()
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    delegate: Loader {
                        required property var modelData
                        width: list.width - 32
                        sourceComponent: modelData.kind === "status" ? statusLine : chatLine
                        Component {
                            id: statusLine
                            Item {
                                implicitHeight: 26
                                Rectangle {
                                    anchors.centerIn: parent
                                    radius: 12
                                    color: "#1d1d22"
                                    width: statusText.implicitWidth + 24
                                    height: 24
                                    Text {
                                        id: statusText
                                        anchors.centerIn: parent
                                        text: modelData.text + "  ·  " + modelData.time
                                        color: Theme.textFaint
                                        font.pixelSize: 12
                                    }
                                }
                            }
                        }
                        Component {
                            id: chatLine
                            Rectangle {
                                implicitHeight: lineRow.implicitHeight + (modelData.ping ? 20 : 0)
                                radius: 10
                                color: modelData.ping ? "#221d36" : "transparent"
                                border.color: modelData.ping ? "#3b3160" : "transparent"
                                RowLayout {
                                    id: lineRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.leftMargin: modelData.ping ? 12 : 0
                                    anchors.rightMargin: modelData.ping ? 12 : 0
                                    spacing: 12
                                    Rectangle {
                                        Layout.alignment: Qt.AlignTop
                                        implicitWidth: 34
                                        implicitHeight: 34
                                        radius: 17
                                        color: modelData.color
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.name.length > 0 ? modelData.name[0].toUpperCase() : "?"
                                            color: "#111113"
                                            font.pixelSize: 14
                                            font.weight: Font.Bold
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3
                                        Row {
                                            spacing: 8
                                            Text {
                                                text: modelData.name
                                                color: Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: modelData.time
                                                color: Theme.textFaint
                                                font.pixelSize: 12
                                                anchors.baseline: parent.children[0].baseline
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.text
                                            color: "#d6d6de"
                                            font.pixelSize: 14
                                            wrapMode: Text.Wrap
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.line
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 10
                    TextField {
                        id: message
                        Layout.fillWidth: true
                        implicitHeight: 44
                        leftPadding: 14
                        placeholderText: qsTr("Write a message... (@name to mention)")
                        placeholderTextColor: Theme.textFaint
                        color: Theme.text
                        font.pixelSize: 14
                        maximumLength: 500
                        background: Rectangle {
                            radius: 10
                            color: Theme.ground
                            border.color: message.activeFocus ? Theme.accent : "#2a2a30"
                        }
                        onAccepted: {
                            room.send(text)
                            text = ""
                        }
                    }
                    PrimaryButton {
                        text: qsTr("Send")
                        implicitHeight: 44
                        onClicked: {
                            room.send(message.text)
                            message.text = ""
                        }
                    }
                }
            }
        }

        // The players.
        Rectangle {
            Layout.fillHeight: !view.narrow
            Layout.fillWidth: view.narrow
            Layout.preferredWidth: view.narrow ? -1 : 300
            Layout.preferredHeight: view.narrow ? Math.min(220, view.height * 0.3) : -1
            radius: 16
            color: Theme.surface
            border.color: Theme.line
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    Text {
                        text: qsTr("Players")
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: room.players.length + (room.slotCount > 0 ? " / " + room.slotCount : "")
                        color: Theme.textFaint
                        font.pixelSize: 13
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.line
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    topMargin: 8
                    model: room.players
                    delegate: Rectangle {
                        id: playerRow
                        required property var modelData
                        width: ListView.view.width - 16
                        x: 8
                        height: 58
                        radius: 10
                        color: hover.hovered ? "#1f1f24" : "transparent"
                        HoverHandler { id: hover }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 12
                            Rectangle {
                                implicitWidth: 36
                                implicitHeight: 36
                                radius: 18
                                color: playerRow.modelData.color
                                Text {
                                    anchors.centerIn: parent
                                    text: playerRow.modelData.name.length > 0 ? playerRow.modelData.name[0].toUpperCase() : "?"
                                    color: "#111113"
                                    font.pixelSize: 15
                                    font.weight: Font.Bold
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Row {
                                    spacing: 6
                                    Text {
                                        text: playerRow.modelData.name
                                        color: Theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Rectangle {
                                        visible: playerRow.modelData.you
                                        radius: 6
                                        color: "#2b2640"
                                        width: youText.implicitWidth + 14
                                        height: 20
                                        Text {
                                            id: youText
                                            anchors.centerIn: parent
                                            text: qsTr("You")
                                            color: Theme.accentText
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: playerRow.modelData.game
                                    color: Theme.textFaint
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
