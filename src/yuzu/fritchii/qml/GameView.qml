// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A game's page in Qt Quick (owner 2026-11-30): cover, name and play time with Play, Play online
// and Favorite, then its settings, its updates and mods, its files and tools. `game` is the C++
// side (FritchiiUi::QuickGameBridge).
Rectangle {
    id: view
    // The rows whose details are open, by name: the rows are rebuilt after each change.
    property var openDetails: ({})
    function toggleDetails(name) {
        const open = Object.assign({}, openDetails)
        open[name] = !open[name]
        openDetails = open
    }
    color: Theme.ground
    property int tab: 0

    component Card: Rectangle {
        default property alias content: inner.data
        property string heading: ""
        property bool accent: false
        radius: 18
        color: accent ? "#1a1630" : Theme.surface
        border.color: accent ? Theme.accentLine : Theme.line
        implicitWidth: 320
        implicitHeight: inner.implicitHeight + 40
        Layout.minimumWidth: 280
        ColumnLayout {
            id: inner
            x: 20
            y: 18
            width: parent.width - 40
            spacing: 10
            Text {
                text: heading
                visible: heading !== ""
                color: Theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
        }
    }
    component Note: Text {
        Layout.fillWidth: true
        color: Theme.textFaint
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        lineHeight: 1.15
    }
    component ChoiceBox: ColumnLayout {
        property int choice: 0
        Layout.fillWidth: true
        spacing: 6
        Text {
            text: game.choices.length > choice ? game.choices[choice].label : ""
            color: Theme.textSoft
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
        Combo {
            Layout.fillWidth: true
            enabled: !game.running
            model: game.choices.length > choice ? game.choices[choice].options : []
            currentIndex: game.choices.length > choice ? game.choices[choice].current : 0
            onActivated: (index) => game.setChoice(choice, index)
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: column.implicitHeight + 64
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: column
            x: 40
            y: 24
            width: flick.width - 80
            spacing: 24

            GhostButton { text: "‹  " + qsTr("Home"); onClicked: game.goBack() }

            RowLayout {
                Layout.fillWidth: true
                spacing: 28
                Image {
                    Layout.preferredWidth: 180
                    Layout.preferredHeight: 180
                    source: game.cover
                    smooth: true
                    mipmap: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        text: game.kicker
                        color: Theme.textFaint
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.2
                    }
                    Text {
                        Layout.fillWidth: true
                        text: game.title
                        color: Theme.text
                        font.pixelSize: 34
                        font.weight: Font.Bold
                        font.letterSpacing: -0.6
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        text: game.meta
                        color: Theme.textMuted
                        font.pixelSize: 14
                    }
                    Row {
                        spacing: 10
                        topPadding: 6
                        PrimaryButton { text: qsTr("Play"); icon: "play"; big: true; onClicked: game.play() }
                        GhostButton { text: qsTr("Play online..."); big: true; onClicked: game.playOnline() }
                        GhostButton {
                            text: game.favorite ? qsTr("In your favourites") : qsTr("Add to favourites")
                            big: true
                            onClicked: game.toggleFavorite()
                        }
                    }
                }
            }

            // The tabs.
            Item {
                Layout.fillWidth: true
                implicitHeight: 44
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.line
                }
                Row {
                    id: tabs
                    height: parent.height
                    spacing: 28
                    Repeater {
                        id: tabRepeater
                        model: [qsTr("This game's settings"), qsTr("Updates, DLC and mods"), qsTr("Files and tools")]
                        delegate: Item {
                            required property int index
                            required property string modelData
                            width: tabLabel.implicitWidth + 8
                            height: tabs.height
                            Text {
                                id: tabLabel
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData
                                color: index === view.tab ? Theme.text : tabArea.containsMouse ? Theme.textSoft : Theme.textMuted
                                font.pixelSize: 15
                                font.weight: index === view.tab ? Font.DemiBold : Font.Medium
                            }
                            MouseArea {
                                id: tabArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: view.tab = index
                            }
                        }
                    }
                }
                Rectangle {
                    readonly property Item target: tabRepeater.count > view.tab ? tabRepeater.itemAt(view.tab) : null
                    anchors.bottom: parent.bottom
                    height: 2
                    radius: 1
                    color: Theme.accent
                    x: target ? target.x : 0
                    width: target ? target.width - 8 : 0
                    Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                }
            }

            // This game's settings.
            RowLayout {
                visible: view.tab === 0
                Layout.fillWidth: true
                spacing: 20
                GridLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    columns: 2
                    columnSpacing: 16
                    rowSpacing: 16
                    // The game's own options, the same as in Settings > Games (owner 2026-12-06).
                    Card {
                        visible: game.options.length > 0
                        Layout.fillWidth: true
                        Layout.columnSpan: 2
                        Layout.alignment: Qt.AlignTop
                        heading: qsTr("This game's options")
                        Repeater {
                            model: game.options
                            delegate: ColumnLayout {
                                id: optionBlock
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    visible: optionBlock.modelData.groupStart === true
                                    text: (optionBlock.modelData.group || "").toUpperCase()
                                    color: Theme.accentText
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 1.1
                                    topPadding: optionBlock.index > 0 ? 12 : 2
                                    bottomPadding: 2
                                }
                                SettingRow {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: -18
                                    Layout.rightMargin: -18
                                    title: optionBlock.modelData.label
                                    description: optionBlock.modelData.description
                                    details: optionBlock.modelData.details
                                    guide: optionBlock.modelData.guide || null
                                    locked: !optionBlock.modelData.enabled
                                    expanded: view.openDetails[optionBlock.modelData.label] === true
                                    onToggleDetails: view.toggleDetails(optionBlock.modelData.label)
                                    SettingControl {
                                        entry: optionBlock.modelData
                                        onPicked: (value) => game.setOption(optionBlock.modelData.row, value)
                                    }
                                }
                            }
                        }
                        Note { text: qsTr("The same options as in Settings > Games: a change here shows there too.") }
                    }
                    Card {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        heading: qsTr("Picture")
                        ChoiceBox { choice: 0 }
                        ChoiceBox { choice: 1 }
                        Note { text: qsTr("DLSS needs an NVIDIA RTX card. \"As in Settings\" follows your main settings.") }
                    }
                    Card {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        heading: qsTr("Console")
                        ChoiceBox { choice: 2 }
                        ChoiceBox { choice: 3 }
                        Note { text: qsTr("TV: the best picture. Handheld: lighter for small cards.") }
                    }
                    Card {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        heading: qsTr("Shaders")
                        Note { text: qsTr("Shaders this game has already used are kept, so effects don't stutter the next time. Clear them only if the picture looks wrong after an update.") }
                        GhostButton { text: qsTr("Delete Shader Cache..."); enabled: !game.running; onClicked: game.deleteShaderCache() }
                    }
                }
                ColumnLayout {
                    Layout.preferredWidth: 340
                    Layout.maximumWidth: 340
                    Layout.alignment: Qt.AlignTop
                    spacing: 16
                    Card {
                        visible: game.running
                        Layout.fillWidth: true
                        accent: true
                        heading: qsTr("A game is running")
                        Note { text: qsTr("Close the game to change them here."); color: "#b9b4cc" }
                    }
                    Card {
                        visible: game.recommended
                        Layout.fillWidth: true
                        accent: true
                        heading: qsTr("Recommended settings")
                        Note { text: qsTr("Cervin has settings made for this game: smoother races, especially online."); color: "#b9b4cc" }
                        PrimaryButton { text: qsTr("Recommended settings for this game..."); onClicked: game.openAllSettings() }
                    }
                    Card {
                        Layout.fillWidth: true
                        heading: qsTr("All the game's settings")
                        Note { text: qsTr("Graphics, audio, controls and more, for this game only. Everything else follows your Settings.") }
                        GhostButton { text: qsTr("Open"); onClicked: game.openAllSettings() }
                    }
                }
            }

            // Updates, DLC and mods.
            ColumnLayout {
                visible: view.tab === 1
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: game.addons
                    delegate: Rectangle {
                        required property string modelData
                        Layout.fillWidth: true
                        implicitHeight: 50
                        radius: 12
                        color: Theme.surface
                        border.color: Theme.line
                        Text {
                            x: 18
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData
                            color: Theme.text
                            font.pixelSize: 14
                        }
                    }
                }
                Note {
                    visible: game.addons.length === 0
                    text: qsTr("No update, DLC or mod installed for this game.")
                    font.pixelSize: 14
                }
                Note { text: qsTr("To add an update or a DLC, use File > Install Files. Mods go in the mod folder (Files and tools > Open Mod Data Location).") }
            }

            // Files and tools: the game list's right-click entries as buttons.
            ColumnLayout {
                visible: view.tab === 2
                Layout.fillWidth: true
                spacing: 12
                GhostButton { text: qsTr("Manage saves..."); onClicked: game.manageSaves() }
                Repeater {
                    model: game.actions
                    delegate: ColumnLayout {
                        id: actionRow
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            visible: actionRow.index === 0 || game.actions[actionRow.index - 1].group !== actionRow.modelData.group
                            text: actionRow.modelData.group
                            color: Theme.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            topPadding: 8
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 44
                            radius: 12
                            color: actionArea.containsMouse && actionRow.modelData.enabled ? Theme.raised : Theme.surface
                            border.color: Theme.line
                            opacity: actionRow.modelData.enabled ? 1 : 0.45
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                            Text {
                                x: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: actionRow.modelData.text
                                color: Theme.text
                                font.pixelSize: 14
                            }
                            MouseArea {
                                id: actionArea
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: actionRow.modelData.enabled
                                cursorShape: Qt.PointingHandCursor
                                onClicked: game.runAction(actionRow.modelData.index)
                            }
                        }
                    }
                }
            }
        }
    }
}
