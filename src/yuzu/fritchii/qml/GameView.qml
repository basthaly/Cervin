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
    // Settings' bridge, for this game's own settings (null until Settings has loaded).
    readonly property var gs: game.gameSettings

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
                Layout.fillWidth: true
                text: heading
                visible: heading !== ""
                color: Theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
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

            // This game's settings (owner 2026-12-06): only what differs from Settings, the
            // duplicates, and a way to give the game a value of its own. Settings itself sets
            // the global values only.
            RowLayout {
                visible: view.tab === 0
                Layout.fillWidth: true
                spacing: 20
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 16

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 14
                        color: "#1a1630"
                        border.color: Theme.accentLine
                        implicitHeight: bannerRow.implicitHeight + 24
                        RowLayout {
                            id: bannerRow
                            x: 16
                            y: 12
                            width: parent.width - 32
                            spacing: 12
                            Icon { d: Theme.icons.sliders; color: Theme.accentText; size: 18 }
                            Text {
                                Layout.fillWidth: true
                                text: game.running ? qsTr("A game is running: close it to change this game's settings.")
                                      : qsTr("You are setting %1 only. Everything it does not change follows your Settings.").arg(game.title)
                                color: Theme.accentText
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // The game's own options, the same as in Settings > Games (owner 2026-12-06).
                    Card {
                        visible: game.options.length > 0
                        Layout.fillWidth: true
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

                    // What differs from Settings.
                    Card {
                        id: ownCard
                        property bool picking: false
                        Layout.fillWidth: true
                        heading: qsTr("Different from your Settings (%1)").arg(view.gs ? view.gs.gameOverrides.length : 0)
                        Repeater {
                            model: view.gs ? view.gs.gameOverrides : []
                            delegate: SettingRow {
                                id: ownRow
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: -18
                                Layout.rightMargin: -18
                                title: modelData.label
                                description: modelData.description
                                details: modelData.details
                                guide: modelData.guide || null
                                globalText: modelData.globalText
                                showBack: true
                                compact: true
                                locked: game.running
                                expanded: view.openDetails["own:" + modelData.label] === true
                                onToggleDetails: view.toggleDetails("own:" + modelData.label)
                                onReset: view.gs.resetGameValue(ownRow.modelData.entry)
                                SettingControl {
                                    about: false
                                    entry: ownRow.modelData
                                    onPicked: (value) => view.gs.setGameValue(ownRow.modelData.entry, value)
                                }
                            }
                        }
                        Note {
                            visible: view.gs !== null && view.gs.gameReady && view.gs.gameOverrides.length === 0
                            text: qsTr("This game follows all your Settings.")
                            font.pixelSize: 13
                        }
                        RowLayout {
                            Layout.topMargin: 4
                            spacing: 10
                            PrimaryButton {
                                text: ownCard.picking ? qsTr("Close the list") : qsTr("Change a setting for this game")
                                icon: ownCard.picking ? "" : "plus"
                                enabled: view.gs !== null && view.gs.gameReady
                                onClicked: {
                                    ownCard.picking = !ownCard.picking
                                    pickSearch.text = ""
                                }
                            }
                        }
                        // The settings the game can have a value of its own for.
                        ColumnLayout {
                            visible: ownCard.picking
                            Layout.fillWidth: true
                            spacing: 6
                            TextField {
                                id: pickSearch
                                Layout.fillWidth: true
                                implicitHeight: 40
                                leftPadding: 14
                                placeholderText: qsTr("Search a setting: VSync, resolution, DLSS...")
                                placeholderTextColor: Theme.textFaint
                                color: Theme.text
                                font.pixelSize: 13
                                background: Rectangle {
                                    radius: 10
                                    color: "#17171b"
                                    border.color: pickSearch.activeFocus ? Theme.accent : "#24242a"
                                }
                            }
                            Repeater {
                                model: {
                                    const all = view.gs ? view.gs.gameCandidates : []
                                    const query = pickSearch.text.trim().toLowerCase()
                                    const found = query === "" ? all : all.filter((c) =>
                                        c.label.toLowerCase().indexOf(query) >= 0 ||
                                        c.description.toLowerCase().indexOf(query) >= 0)
                                    return found.slice(0, 40)
                                }
                                delegate: Rectangle {
                                    id: pickRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: pickColumn.implicitHeight + 16
                                    radius: 10
                                    color: pickArea.containsMouse ? Theme.raised : "transparent"
                                    border.color: Theme.line
                                    ColumnLayout {
                                        id: pickColumn
                                        x: 14
                                        width: parent.width - 28
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 2
                                        RowLayout {
                                            spacing: 8
                                            Text {
                                                text: pickRow.modelData.label
                                                color: Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: pickRow.modelData.category
                                                color: Theme.textFaint
                                                font.pixelSize: 11
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            visible: text !== ""
                                            text: pickRow.modelData.description
                                            color: Theme.textMuted
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }
                                    MouseArea {
                                        id: pickArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            const added = pickRow.modelData
                                            ownCard.picking = false
                                            if (view.openDetails["own:" + added.label] !== true) view.toggleDetails("own:" + added.label)
                                            view.gs.addGameSetting(added.entry)
                                        }
                                    }
                                }
                            }
                            Note { text: qsTr("The game starts with your Settings' value: change it in the list above.") }
                        }
                    }

                    // Own values that are the same as the global ones.
                    Card {
                        visible: view.gs !== null && view.gs.gameDuplicates.length > 0
                        Layout.fillWidth: true
                        heading: qsTr("Duplicates (%1)").arg(view.gs ? view.gs.gameDuplicates.length : 0)
                        Note {
                            text: qsTr("This game keeps its own value, the same as in your Settings: if you change your Settings later, it will not follow. Clean them up unless you want to freeze them.")
                            color: Theme.warn
                        }
                        Repeater {
                            model: view.gs ? view.gs.gameDuplicates : []
                            delegate: RowLayout {
                                id: dupRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 12
                                Text {
                                    text: dupRow.modelData.label
                                    color: Theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: dupRow.modelData.valueText
                                    color: Theme.textMuted
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                                GhostButton {
                                    text: qsTr("Follow Settings")
                                    enabled: !game.running
                                    onClicked: view.gs.resetGameValue(dupRow.modelData.entry)
                                }
                            }
                        }
                        GhostButton {
                            text: qsTr("Clean them all up")
                            enabled: !game.running
                            onClicked: view.gs.cleanDuplicates()
                        }
                    }

                    Card {
                        Layout.fillWidth: true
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
                    // Recommended settings, one by one (moved from Settings, 2026-12-06).
                    Card {
                        id: recoCard
                        visible: view.gs !== null && view.gs.reco.length > 0
                        Layout.fillWidth: true
                        Layout.maximumWidth: 340
                        accent: true
                        heading: view.gs ? view.gs.recoTitle : ""
                        // Each setting with your value, the recommended one and why (owner
                        // 2026-12-06: "on ne sait pas ce que l'on change et pourquoi"). The ones to
                        // change first, with a tick each; the ones already set below.
                        readonly property var toChange: view.gs ? view.gs.reco.map((r, i) => Object.assign({ index: i }, r)).filter((r) => !r.same) : []
                        readonly property var alreadySet: view.gs ? view.gs.reco.filter((r) => r.same) : []
                        readonly property int picked: toChange.filter((r) => r.picked).length
                        property bool showSet: false
                        Note {
                            text: recoCard.toChange.length === 0
                                  ? qsTr("Tested by Cervin. This game already uses all of them.")
                                  : qsTr("Tested by Cervin. %n of them would change this game's settings: untick the ones you don't want. You can change any of them afterwards.", "", recoCard.toChange.length)
                            color: "#b9b4cc"
                        }
                        Text {
                            visible: recoCard.toChange.length > 0
                            text: qsTr("To change (%1)").arg(recoCard.toChange.length)
                            color: Theme.accentText
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: 0.8
                            topPadding: 4
                        }
                        Repeater {
                            model: recoCard.toChange
                            delegate: Rectangle {
                                id: recoRow
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: recoLine.implicitHeight + 14
                                radius: 8
                                color: recoArea.containsMouse ? "#221d38" : "transparent"
                                opacity: modelData.picked ? 1 : 0.55
                                RowLayout {
                                    id: recoLine
                                    x: 4
                                    width: parent.width - 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 10
                                    Rectangle {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.topMargin: 1
                                        implicitWidth: 18
                                        implicitHeight: 18
                                        radius: 5
                                        color: recoRow.modelData.picked ? Theme.accent : "transparent"
                                        border.color: recoRow.modelData.picked ? Theme.accent : "#4a4560"
                                        border.width: 1.5
                                        Icon {
                                            anchors.centerIn: parent
                                            visible: recoRow.modelData.picked
                                            d: Theme.icons.check
                                            color: Theme.accentInk
                                            stroke: 2.4
                                            size: 12
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3
                                        Text {
                                            Layout.fillWidth: true
                                            text: recoRow.modelData.label
                                            color: Theme.text
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: recoRow.modelData.yours + "  →  <b>" + recoRow.modelData.recommended + "</b>"
                                            textFormat: Text.StyledText
                                            color: Theme.accentText
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: recoRow.modelData.why
                                            color: "#b9b4cc"
                                            font.pixelSize: 12
                                            font.italic: true
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                                MouseArea {
                                    id: recoArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: view.gs.togglePick(recoRow.modelData.index)
                                }
                            }
                        }
                        RowLayout {
                            visible: recoCard.toChange.length > 0
                            Layout.topMargin: 2
                            spacing: 8
                            GhostButton { text: qsTr("Untick all"); onClicked: view.gs.pickNone() }
                            PrimaryButton {
                                text: qsTr("Apply (%1)").arg(recoCard.picked)
                                enabled: !game.running && recoCard.picked > 0
                                onClicked: view.gs.applyRecommended()
                            }
                        }
                        // Folded: nothing to do there.
                        Item {
                            visible: recoCard.alreadySet.length > 0
                            Layout.topMargin: 4
                            implicitWidth: setHeader.implicitWidth
                            implicitHeight: setHeader.implicitHeight + 4
                            Row {
                                id: setHeader
                                spacing: 6
                                Icon { anchors.verticalCenter: parent.verticalCenter; d: Theme.icons.check; color: Theme.good; size: 14 }
                                Text {
                                    text: qsTr("Already set (%1)").arg(recoCard.alreadySet.length)
                                    color: Theme.good
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                                Icon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    d: Theme.icons.chevron
                                    color: Theme.good
                                    size: 13
                                    rotation: recoCard.showSet ? 180 : 0
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                cursorShape: Qt.PointingHandCursor
                                onClicked: recoCard.showSet = !recoCard.showSet
                            }
                        }
                        Repeater {
                            model: recoCard.showSet ? recoCard.alreadySet : []
                            delegate: RowLayout {
                                id: setRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 10
                                Icon {
                                    Layout.alignment: Qt.AlignTop
                                    Layout.topMargin: 2
                                    d: Theme.icons.check
                                    color: Theme.good
                                    size: 14
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Text {
                                        Layout.fillWidth: true
                                        text: setRow.modelData.label + " · " + setRow.modelData.recommended
                                        color: Theme.textSoft
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.WordWrap
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: setRow.modelData.why
                                        color: Theme.textFaint
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }
                    }
                    Card {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 340
                        heading: qsTr("Your Settings")
                        Note { text: qsTr("Everything this game does not change follows your Settings, for every game.") }
                        GhostButton { text: qsTr("Open Settings"); onClicked: game.openAllSettings() }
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
