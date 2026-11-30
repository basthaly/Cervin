// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Cervin's home screen in Qt Quick (owner 2026-11-30): greeting and search, the game to continue,
// the library with tabs. `home` is the C++ side (FritchiiUi::QuickHomeBridge).
Rectangle {
    id: view
    color: Theme.ground
    property int tab: 0   // 0 all, 1 played, 2 favourites

    function shown() {
        const query = search.text.trim().toLowerCase()
        let list = home.games.filter((game) => {
            if (query !== "" && game.title.toLowerCase().indexOf(query) < 0) return false
            if (view.tab === 1 && !game.played) return false
            if (view.tab === 2 && !game.favorite) return false
            return true
        })
        if (view.tab === 1) {
            list.sort((a, b) => b.seconds - a.seconds)
        }
        return list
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
            y: 28
            width: flick.width - 80
            spacing: 28

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    spacing: 4
                    Text {
                        text: home.greeting
                        color: Theme.text
                        font.pixelSize: 30
                        font.weight: Font.Bold
                        font.letterSpacing: -0.4
                    }
                    Text {
                        text: home.summary
                        color: Theme.textMuted
                        font.pixelSize: 14
                    }
                }
                Item { Layout.fillWidth: true }
                TextField {
                    id: search
                    implicitWidth: 300
                    implicitHeight: 44
                    leftPadding: 42
                    placeholderText: qsTr("Search a game")
                    placeholderTextColor: Theme.textFaint
                    color: Theme.text
                    font.pixelSize: 14
                    background: Rectangle {
                        radius: 12
                        color: "#17171b"
                        border.color: search.activeFocus ? Theme.accent : "#24242a"
                        Behavior on border.color { ColorAnimation { duration: Theme.fast } }
                        Icon {
                            x: 14
                            anchors.verticalCenter: parent.verticalCenter
                            d: Theme.icons.search
                            color: Theme.textFaint
                            size: 17
                        }
                    }
                }
                GhostButton { text: qsTr("Saves"); implicitHeight: 44; onClicked: home.openSaves() }
                GhostButton { text: qsTr("Add games"); icon: "plus"; implicitHeight: 44; onClicked: home.addGames() }
            }

            // The game to continue.
            Rectangle {
                visible: home.hero.path !== undefined && home.hero.path !== ""
                Layout.fillWidth: true
                implicitHeight: heroRow.implicitHeight + 48
                radius: 22
                color: Theme.surface
                border.color: Theme.line

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onClicked: home.showMenu(home.hero.path)
                }
                RowLayout {
                    id: heroRow
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 30
                    Image {
                        Layout.preferredWidth: 210
                        Layout.preferredHeight: 210
                        source: home.hero.cover !== undefined ? home.hero.cover : ""
                        sourceSize: Qt.size(420, 420)
                        smooth: true
                        mipmap: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            text: home.hero.kicker !== undefined ? home.hero.kicker : ""
                            color: Theme.accent
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            font.letterSpacing: 1.4
                        }
                        Text {
                            Layout.fillWidth: true
                            text: home.hero.title !== undefined ? home.hero.title : ""
                            color: Theme.text
                            font.pixelSize: 34
                            font.weight: Font.Bold
                            font.letterSpacing: -0.6
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            text: home.hero.meta !== undefined ? home.hero.meta : ""
                            color: Theme.textMuted
                            font.pixelSize: 14
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: home.hero.chips !== undefined ? home.hero.chips : []
                                delegate: Rectangle {
                                    required property string modelData
                                    radius: 8
                                    color: Theme.raised
                                    width: chipText.implicitWidth + 20
                                    height: 28
                                    Text {
                                        id: chipText
                                        anchors.centerIn: parent
                                        text: modelData
                                        color: Theme.textSoft
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                }
                            }
                        }
                        Row {
                            spacing: 10
                            topPadding: 6
                            PrimaryButton { text: qsTr("Play"); icon: "play"; big: true; onClicked: home.play(home.hero.path) }
                            GhostButton { text: qsTr("Game page"); big: true; onClicked: home.openGame(home.hero.path) }
                        }
                    }
                    // This game's settings: console mode (a segmented choice) and DLSS priority.
                    ColumnLayout {
                        visible: home.heroChoices.length >= 2
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: 320
                        spacing: 8
                        Text {
                            text: qsTr("This game's settings")
                            color: Theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: home.heroChoices.length > 0 ? home.heroChoices[0].label : ""
                            color: Theme.textSoft
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            topPadding: 4
                        }
                        Segmented {
                            enabled: !home.running
                            options: home.heroChoices.length > 0
                                     ? home.heroChoices[0].options.map((text) => text.split(" (")[0])
                                     : []
                            current: home.heroChoices.length > 0 ? home.heroChoices[0].current : 0
                            onPicked: (index) => home.setHeroChoice(home.heroChoices[0].choice, index)
                        }
                        Text {
                            text: home.heroChoices.length > 1 ? home.heroChoices[1].label : ""
                            color: Theme.textSoft
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            topPadding: 4
                        }
                        Combo {
                            enabled: !home.running
                            Layout.fillWidth: true
                            model: home.heroChoices.length > 1 ? home.heroChoices[1].options : []
                            currentIndex: home.heroChoices.length > 1 ? home.heroChoices[1].current : 0
                            onActivated: (index) => home.setHeroChoice(home.heroChoices[1].choice, index)
                        }
                    }
                }
            }

            // The library.
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Text {
                    text: qsTr("Library")
                    color: Theme.text
                    font.pixelSize: 21
                    font.weight: Font.Bold
                }
                Segmented {
                    options: [qsTr("All"), qsTr("Played"), qsTr("Favorites")]
                    current: view.tab
                    onPicked: (index) => view.tab = index
                }
                Item { Layout.fillWidth: true }
                GhostButton { text: qsTr("Detailed list"); onClicked: home.showList() }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 22
                Repeater {
                    model: view.shown()
                    delegate: GameCover {
                        required property var modelData
                        name: modelData.title
                        cover: modelData.cover
                        meta: modelData.time
                        selected: modelData.path === home.hero.path
                        onClicked: home.openGame(modelData.path)
                        onMenuRequested: home.showMenu(modelData.path)
                    }
                }
            }
            Text {
                visible: view.shown().length === 0 && home.games.length > 0
                text: qsTr("No game matches.")
                color: Theme.textFaint
                font.pixelSize: 14
            }
        }
    }
}
