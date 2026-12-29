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
    Connections {
        target: game
        function onOpened() { view.tab = 0 }
    }
    // Settings' bridge, for this game's own settings (null until Settings has loaded).
    readonly property var gs: game.gameSettings
    // The page's settings: the problem picked (-1 none), the theme, the table's filter.
    property int symptom: -1
    property int theme: 0
    property bool onlyOwn: false

    component Card: Rectangle {
        default property alias content: inner.data
        property string heading: ""
        property bool accent: false
        radius: 18
        color: accent ? "#1a1c20" : Theme.surface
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
    // A choice in a row of choices (a problem, a theme, a filter); `count` shows in a badge.
    component Chip: Rectangle {
        id: chip
        property string text: ""
        property bool on: false
        property int count: 0
        signal clicked()
        radius: 10
        color: on ? Theme.accentSoft : chipArea.containsMouse ? Theme.raised : "transparent"
        border.color: on ? Theme.accentLine : Theme.lineStrong
        implicitWidth: chipRow.implicitWidth + 28
        implicitHeight: 36
        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: chip.text
                color: chip.on ? Theme.accentText : Theme.textSoft
                font.pixelSize: 13
                font.weight: chip.on ? Font.DemiBold : Font.Normal
            }
            Rectangle {
                visible: chip.count > 0
                anchors.verticalCenter: parent.verticalCenter
                radius: 9
                color: Theme.accent
                implicitWidth: Math.max(18, countText.implicitWidth + 10)
                implicitHeight: 18
                Text {
                    id: countText
                    anchors.centerIn: parent
                    text: chip.count
                    color: Theme.accentInk
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
        }
        MouseArea {
            id: chipArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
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
        objectName: "gameFlick"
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

            // This game's settings (owner 2026-12-06): three ways in, by problem, by theme and
            // every setting in a table, all writing the game's own values. Settings itself sets
            // the global values only.
            RowLayout {
                visible: view.tab === 0
                Layout.fillWidth: true
                spacing: 20
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 16

                    // What the game follows, and how far the page opens (owner 2026-12-06: easy
                    // for anyone, "full modulaire" for whoever knows every setting).
                    Rectangle {
                        Layout.fillWidth: true
                        radius: 14
                        color: "#1a1c20"
                        border.color: Theme.accentLine
                        implicitHeight: bannerRow.implicitHeight + 20
                        RowLayout {
                            id: bannerRow
                            x: 16
                            y: 10
                            width: parent.width - 32
                            spacing: 12
                            Icon { d: Theme.icons.sliders; color: Theme.accentText; size: 18 }
                            Text {
                                Layout.fillWidth: true
                                text: game.running ? qsTr("A game is running: close it to change this game's settings.")
                                      : view.gs && view.gs.gameOwnCount > 0
                                        ? qsTr("%1 follows your Settings, except %n setting(s) of its own.", "", view.gs.gameOwnCount).arg(game.title)
                                        : qsTr("%1 follows all your Settings.").arg(game.title)
                                color: Theme.accentText
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                            }
                            Segmented {
                                visible: view.gs !== null && view.gs.gameReady
                                options: [qsTr("Simple"), qsTr("By theme"), qsTr("Expert")]
                                current: view.gs ? view.gs.gameDoor : 0
                                onPicked: (index) => view.gs.gameDoor = index
                            }
                        }
                    }

                    // 1. By problem: what you see, and what helps.
                    Card {
                        visible: view.gs !== null && view.gs.gameReady
                        Layout.fillWidth: true
                        heading: qsTr("A problem in this game?")
                        Note { text: qsTr("Say what you see: Cervin suggests what to change, for this game only.") }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: view.gs ? view.gs.gameSymptoms : []
                                delegate: Chip {
                                    required property var modelData
                                    required property int index
                                    text: modelData.label
                                    on: view.symptom === index
                                    onClicked: view.symptom = view.symptom === index ? -1 : index
                                }
                            }
                        }
                        Repeater {
                            model: view.gs && view.symptom >= 0 && view.symptom < view.gs.gameSymptoms.length
                                   ? view.gs.gameSymptoms[view.symptom].fixes : []
                            delegate: Rectangle {
                                id: fixRow
                                required property var modelData
                                required property int index
                                visible: modelData.label !== ""
                                Layout.fillWidth: true
                                radius: 12
                                color: modelData.done ? Theme.goodSoft : "transparent"
                                border.color: modelData.done ? "#1f3d2b" : Theme.line
                                implicitHeight: fixLine.implicitHeight + 24
                                RowLayout {
                                    id: fixLine
                                    x: 16
                                    width: parent.width - 32
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 16
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3
                                        Text {
                                            text: fixRow.modelData.label
                                            color: Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.StyledText
                                            text: fixRow.modelData.done ? fixRow.modelData.yours
                                                  : fixRow.modelData.yours + "  →  <b>" + fixRow.modelData.proposed + "</b>"
                                            color: Theme.accentText
                                            font.pixelSize: 13
                                            wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            visible: (fixRow.modelData.gain || "") !== ""
                                            Layout.fillWidth: true
                                            text: "+ " + fixRow.modelData.gain
                                            color: "#93c5fd"
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            visible: (fixRow.modelData.cost || "") !== ""
                                            Layout.fillWidth: true
                                            text: "− " + fixRow.modelData.cost
                                            color: Theme.warn
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            visible: fixRow.modelData.undo === true
                                            Layout.fillWidth: true
                                            text: qsTr("Before: %1").arg(fixRow.modelData.before)
                                            color: Theme.textFaint
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                    // One step further each time ("en 1X si pas bon, passe en 0.75").
                                    PrimaryButton {
                                        visible: !fixRow.modelData.done
                                        enabled: !game.running
                                        text: fixRow.modelData.undo === true ? qsTr("Further") : qsTr("Try")
                                        onClicked: view.gs.tryFix(view.symptom, fixRow.index)
                                    }
                                    GhostButton {
                                        visible: fixRow.modelData.undo === true
                                        enabled: !game.running
                                        icon: "undo"
                                        text: qsTr("Undo")
                                        onClicked: view.gs.undoFix(view.symptom, fixRow.index)
                                    }
                                    Row {
                                        visible: fixRow.modelData.done && fixRow.modelData.undo !== true
                                        spacing: 6
                                        Icon { anchors.verticalCenter: parent.verticalCenter; d: Theme.icons.check; color: Theme.good; size: 14 }
                                        Text {
                                            text: fixRow.modelData.ladder ? qsTr("As far as it goes") : qsTr("Already set")
                                            color: Theme.good
                                            font.pixelSize: 13
                                        }
                                    }
                                }
                            }
                        }
                        Note {
                            visible: view.symptom >= 0
                            text: qsTr("Only this game changes. Undo puts back what it had before.")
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

                    // 2. By theme: the usual settings, sorted as in Settings.
                    Card {
                        visible: view.gs !== null && view.gs.gameReady && view.gs.gameDoor >= 1
                        Layout.fillWidth: true
                        heading: qsTr("By theme")
                        Note { text: qsTr("The same settings as in Settings. A value changed here becomes this game's own; the arrow brings back your Settings' value.") }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: view.gs ? view.gs.gameThemes : []
                                delegate: Chip {
                                    required property string modelData
                                    required property int index
                                    text: modelData
                                    on: view.theme === index
                                    count: view.gs ? view.gs.gameAll.filter((r) => r.theme === index && (r.own || r.duplicate)).length : 0
                                    onClicked: view.theme = index
                                }
                            }
                        }
                        Repeater {
                            model: view.gs ? view.gs.gameAll.filter((r) => r.theme === view.theme && r.tier < 2) : []
                            delegate: SettingRow {
                                id: themeRow
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: -18
                                Layout.rightMargin: -18
                                title: modelData.label
                                description: modelData.description
                                details: modelData.details
                                guide: modelData.guide || null
                                compact: true
                                ownBadge: modelData.own
                                globalText: modelData.own ? modelData.globalText : ""
                                note: modelData.own ? "" : modelData.duplicate
                                      ? qsTr("Same as your Settings, but kept for this game") : qsTr("Follows your Settings")
                                showBack: modelData.own || modelData.duplicate
                                locked: game.running
                                expanded: view.openDetails["theme:" + modelData.label] === true
                                onToggleDetails: view.toggleDetails("theme:" + modelData.label)
                                onReset: view.gs.resetGameValue(themeRow.modelData.entry)
                                SettingControl {
                                    about: false
                                    entry: themeRow.modelData
                                    onPicked: (value) => view.gs.setGameValue(themeRow.modelData.entry, value)
                                }
                            }
                        }
                        Note {
                            visible: view.gs !== null && view.gs.gameDoor < 2
                            text: qsTr("The rarer settings are in Expert, at the top of the page.")
                        }
                    }

                    // 3. Expert: every setting in a table.
                    Card {
                        visible: view.gs !== null && view.gs.gameReady && view.gs.gameDoor >= 2
                        Layout.fillWidth: true
                        heading: qsTr("Every setting")
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            TextField {
                                id: tableSearch
                                Layout.fillWidth: true
                                implicitHeight: 38
                                leftPadding: 14
                                placeholderText: qsTr("Search: VSync, ASTC, DLSS...")
                                placeholderTextColor: Theme.textFaint
                                color: Theme.text
                                font.pixelSize: 13
                                background: Rectangle {
                                    radius: 10
                                    color: "#16181b"
                                    border.color: tableSearch.activeFocus ? Theme.accent : "#24272c"
                                }
                            }
                            Chip {
                                text: qsTr("Only this game's own")
                                on: view.onlyOwn
                                onClicked: view.onlyOwn = !view.onlyOwn
                            }
                        }
                        Note {
                            visible: view.gs !== null && view.gs.gameDuplicates.length > 0
                            text: qsTr("%n setting(s) keep a value of their own that is the same as your Settings: if you change your Settings later, they will not follow.", "", view.gs ? view.gs.gameDuplicates.length : 0)
                            color: Theme.warn
                        }
                        GhostButton {
                            visible: view.gs !== null && view.gs.gameDuplicates.length > 0
                            enabled: !game.running
                            text: qsTr("Let them follow your Settings")
                            onClicked: view.gs.cleanDuplicates()
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            spacing: 12
                            Text { Layout.fillWidth: true; text: qsTr("Setting"); color: Theme.textFaint; font.pixelSize: 11; font.weight: Font.DemiBold }
                            Text { Layout.preferredWidth: 180; text: qsTr("Your Settings"); color: Theme.textFaint; font.pixelSize: 11; font.weight: Font.DemiBold }
                            Text { Layout.preferredWidth: 300; text: qsTr("This game"); color: Theme.textFaint; font.pixelSize: 11; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignRight }
                            Item { Layout.preferredWidth: 40 }
                        }
                        Repeater {
                            model: {
                                const all = view.gs ? view.gs.gameAll : []
                                const query = tableSearch.text.trim().toLowerCase()
                                return all.filter((r) => (!view.onlyOwn || r.own || r.duplicate) &&
                                    (query === "" || r.label.toLowerCase().indexOf(query) >= 0 ||
                                     r.description.toLowerCase().indexOf(query) >= 0))
                            }
                            delegate: ColumnLayout {
                                id: cell
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 0
                                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 8
                                    Layout.bottomMargin: 8
                                    spacing: 12
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text {
                                            Layout.fillWidth: true
                                            text: cell.modelData.label
                                            color: cell.modelData.own ? Theme.accentText : Theme.text
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: [view.gs ? view.gs.gameThemes[cell.modelData.theme] : "",
                                                   cell.modelData.tier === 2 ? qsTr("expert") : cell.modelData.tier === 1 ? qsTr("advanced") : "",
                                                   cell.modelData.duplicate ? qsTr("same as your Settings, kept") : ""]
                                                  .filter((part) => part !== "").join(" · ")
                                            color: cell.modelData.duplicate ? Theme.warn : Theme.textFaint
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                        }
                                    }
                                    Text {
                                        Layout.preferredWidth: 180
                                        text: cell.modelData.globalText
                                        color: Theme.textMuted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                    SettingControl {
                                        Layout.preferredWidth: Math.max(300, implicitWidth)
                                        about: false
                                        enabled: !game.running
                                        opacity: game.running ? 0.5 : 1
                                        entry: cell.modelData
                                        onPicked: (value) => view.gs.setGameValue(cell.modelData.entry, value)
                                    }
                                    Item {
                                        Layout.preferredWidth: 40
                                        implicitHeight: 36
                                        GhostButton {
                                            anchors.centerIn: parent
                                            visible: cell.modelData.own || cell.modelData.duplicate
                                            enabled: !game.running
                                            icon: "undo"
                                            onClicked: view.gs.resetGameValue(cell.modelData.entry)
                                        }
                                    }
                                }
                            }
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
                            color: "#b9bdc4"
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
                                color: recoArea.containsMouse ? "#26292f" : "transparent"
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
                                        border.color: recoRow.modelData.picked ? Theme.accent : "#4a4f57"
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
                                            color: "#b9bdc4"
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
