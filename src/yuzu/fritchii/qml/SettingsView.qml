// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Settings in Qt Quick (owner 2026-11-30): global or for one game, three levels in Graphics,
// presets, recommended settings to pick one by one. `settings` is the C++ side
// (FritchiiUi::QuickSettingsBridge).
Rectangle {
    id: view
    color: Theme.ground

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // The sidebar.
        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 270
            color: Theme.ground
            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: "#1a1a1f"
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                anchors.topMargin: 28
                spacing: 12
                Text {
                    text: qsTr("Settings")
                    color: Theme.text
                    font.pixelSize: 24
                    font.weight: Font.Bold
                    leftPadding: 8
                }
                TextField {
                    id: search
                    Layout.fillWidth: true
                    implicitHeight: 42
                    leftPadding: 40
                    placeholderText: qsTr("Search a setting")
                    placeholderTextColor: Theme.textFaint
                    color: Theme.text
                    font.pixelSize: 13
                    onTextChanged: settings.search = text
                    background: Rectangle {
                        radius: 11
                        color: "#17171b"
                        border.color: search.activeFocus ? Theme.accent : "#24242a"
                        Icon {
                            x: 13
                            anchors.verticalCenter: parent.verticalCenter
                            d: Theme.icons.search
                            color: Theme.textFaint
                            size: 16
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    implicitHeight: categories.implicitHeight
                    Rectangle {
                        width: parent.width
                        height: 40
                        radius: 11
                        color: Theme.accentSoft
                        visible: settings.search === ""
                        y: settings.category * 44
                        Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }
                    Column {
                        id: categories
                        width: parent.width
                        spacing: 4
                        Repeater {
                            model: settings.categories
                            delegate: Item {
                                required property int index
                                required property string modelData
                                width: categories.width
                                height: 40
                                Text {
                                    x: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData
                                    color: index === settings.category && settings.search === "" ? "#ddd6fe" : catArea.containsMouse ? Theme.text : Theme.textMuted
                                    font.pixelSize: 14
                                    font.weight: index === settings.category ? Font.DemiBold : Font.Medium
                                }
                                MouseArea {
                                    id: catArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        search.text = ""
                                        settings.category = index
                                    }
                                }
                            }
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                GhostButton {
                    Layout.fillWidth: true
                    text: qsTr("Classic window")
                    onClicked: settings.openClassic()
                }
            }
        }

        // The page.
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: content.implicitHeight + 60
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: content
                x: 40
                y: 28
                width: Math.min(flick.width - 80, 1040)
                spacing: 22

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: settings.search !== "" ? qsTr("Results") : settings.categories[settings.category]
                            color: Theme.text
                            font.pixelSize: 28
                            font.weight: Font.Bold
                            font.letterSpacing: -0.4
                        }
                        Text {
                            Layout.fillWidth: true
                            text: settings.running ? qsTr("A game is running: some settings wait until it stops.")
                                  : settings.scope === 0 ? qsTr("For every game. Each game can change what it wants on its page. Changes apply right away.")
                                  : qsTr("Only for %1. Everything else follows the global settings.").arg(settings.scopes[settings.scope])
                            color: Theme.textMuted
                            font.pixelSize: 14
                            wrapMode: Text.WordWrap
                        }
                    }
                    ColumnLayout {
                        spacing: 6
                        Text {
                            text: qsTr("Settings for")
                            color: Theme.textFaint
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Combo {
                            implicitWidth: 280
                            model: settings.scopes
                            currentIndex: settings.scope
                            onActivated: (index) => settings.scope = index
                        }
                    }
                }

                // The players (Controls, 2026-11-30): each one's controller; Configure opens the
                // classic page on that player to connect it and map its buttons.
                ColumnLayout {
                    visible: (settings.extra.players || []).length > 0
                    Layout.fillWidth: true
                    spacing: 12
                    Text {
                        text: qsTr("Players")
                        color: Theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 12
                        Repeater {
                            model: settings.extra.players || []
                            delegate: Rectangle {
                                id: playerCard
                                required property var modelData
                                width: 236
                                height: 138
                                radius: 16
                                color: Theme.surface
                                border.color: modelData.connected ? Theme.accentLine : Theme.line
                                Column {
                                    x: 16
                                    y: 14
                                    width: parent.width - 32
                                    spacing: 4
                                    Row {
                                        spacing: 8
                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 8
                                            height: 8
                                            radius: 4
                                            color: playerCard.modelData.connected ? Theme.good : "#3a3a44"
                                        }
                                        Text {
                                            text: playerCard.modelData.name
                                            color: Theme.text
                                            font.pixelSize: 15
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                    Text {
                                        width: parent.width
                                        text: playerCard.modelData.connected ? playerCard.modelData.type : qsTr("Not connected")
                                        color: playerCard.modelData.connected ? Theme.textSoft : Theme.textFaint
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        visible: playerCard.modelData.connected
                                        text: playerCard.modelData.device
                                        color: Theme.textFaint
                                        font.pixelSize: 12
                                    }
                                }
                                GhostButton {
                                    anchors.left: parent.left
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 12
                                    text: qsTr("Configure")
                                    enabled: !settings.running
                                    opacity: enabled ? 1 : 0.5
                                    onClicked: settings.configurePlayer(playerCard.modelData.index)
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("Configure opens the controls of that player: connect it, choose its controller and map its buttons.")
                        color: Theme.textFaint
                        font.pixelSize: 13
                    }
                    Text {
                        Layout.topMargin: 8
                        text: qsTr("Options")
                        color: Theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                }

                // The game folders (Folders and games).
                Rectangle {
                    visible: settings.extra.folders !== undefined
                    Layout.fillWidth: true
                    radius: 18
                    color: Theme.surface
                    border.color: Theme.line
                    implicitHeight: folderColumn.implicitHeight + 36
                    ColumnLayout {
                        id: folderColumn
                        x: 20
                        y: 18
                        width: parent.width - 40
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            ColumnLayout {
                                spacing: 2
                                Text {
                                    text: qsTr("Game folders")
                                    color: Theme.text
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    text: qsTr("Where Cervin looks for your games. Subfolders: it looks inside them too.")
                                    color: Theme.textFaint
                                    font.pixelSize: 13
                                }
                            }
                            Item { Layout.fillWidth: true }
                            PrimaryButton {
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                text: qsTr("Add a folder")
                                icon: "plus"
                                onClicked: settings.addFolder()
                            }
                        }
                        Repeater {
                            model: settings.extra.folders || []
                            delegate: Rectangle {
                                id: folderRow
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 56
                                radius: 12
                                color: Theme.ground
                                border.color: Theme.line
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 10
                                    spacing: 12
                                    Icon {
                                        d: Theme.icons.folder
                                        size: 18
                                        color: Theme.textMuted
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: folderRow.modelData.path
                                        color: Theme.textSoft
                                        font.pixelSize: 14
                                        elide: Text.ElideMiddle
                                    }
                                    Text {
                                        text: qsTr("Subfolders")
                                        color: Theme.textFaint
                                        font.pixelSize: 13
                                    }
                                    Toggle {
                                        checked: folderRow.modelData.deep
                                        onToggled: (on) => settings.setDeepScan(folderRow.modelData.index, on)
                                    }
                                    GhostButton {
                                        text: qsTr("Remove")
                                        onClicked: settings.removeFolder(folderRow.modelData.index)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: (settings.extra.folders || []).length === 0
                            text: qsTr("No folder yet: add the one your games are in.")
                            color: Theme.textFaint
                            font.pixelSize: 13
                        }
                    }
                }

                // Where Cervin keeps its data (Folders and games).
                Rectangle {
                    visible: settings.extra.paths !== undefined
                    Layout.fillWidth: true
                    radius: 18
                    color: Theme.surface
                    border.color: Theme.line
                    implicitHeight: pathColumn.implicitHeight + 36
                    ColumnLayout {
                        id: pathColumn
                        x: 20
                        y: 18
                        width: parent.width - 40
                        spacing: 10
                        Text {
                            text: qsTr("Data folders")
                            color: Theme.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Repeater {
                            model: settings.extra.paths || []
                            delegate: RowLayout {
                                id: pathRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: pathRow.modelData.name
                                        color: Theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: pathRow.modelData.path
                                        color: Theme.textFaint
                                        font.pixelSize: 13
                                        elide: Text.ElideMiddle
                                    }
                                }
                                GhostButton {
                                    text: qsTr("Change")
                                    enabled: !settings.running
                                    opacity: enabled ? 1 : 0.5
                                    onClicked: settings.browsePath(pathRow.modelData.id)
                                }
                            }
                        }
                    }
                }

                // The shortcuts: click one, then press the keys (Backspace clears it).
                Rectangle {
                    visible: settings.extra.shortcuts !== undefined
                    Layout.fillWidth: true
                    radius: 18
                    color: Theme.surface
                    border.color: Theme.line
                    implicitHeight: shortcutColumn.implicitHeight + 36
                    property int capturing: -1
                    id: shortcutCard
                    ColumnLayout {
                        id: shortcutColumn
                        x: 20
                        y: 18
                        width: parent.width - 40
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: qsTr("Click a shortcut, then press the new keys. Backspace removes it, Escape cancels.")
                            color: Theme.textFaint
                            font.pixelSize: 13
                        }
                        Text {
                            visible: (settings.extra.conflict || "").length > 0
                            text: settings.extra.conflict || ""
                            color: Theme.warn
                            font.pixelSize: 13
                        }
                        Repeater {
                            model: settings.extra.shortcuts || []
                            delegate: ColumnLayout {
                                id: groupColumn
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    Layout.topMargin: 12
                                    text: groupColumn.modelData.name
                                    color: Theme.textMuted
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    font.capitalization: Font.AllUppercase
                                }
                                Repeater {
                                    model: groupColumn.modelData.items
                                    delegate: Rectangle {
                                        id: keyRow
                                        required property var modelData
                                        readonly property bool listening: shortcutCard.capturing === modelData.id
                                        Layout.fillWidth: true
                                        implicitHeight: 46
                                        radius: 10
                                        color: keyHover.hovered ? "#1b1b21" : "transparent"
                                        HoverHandler { id: keyHover }
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 6
                                            spacing: 10
                                            Text {
                                                Layout.fillWidth: true
                                                text: keyRow.modelData.name
                                                color: Theme.textSoft
                                                font.pixelSize: 14
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                visible: keyRow.modelData.controller.length > 0
                                                text: keyRow.modelData.controller
                                                color: Theme.textFaint
                                                font.pixelSize: 12
                                            }
                                            // The keys: click to change.
                                            Rectangle {
                                                id: keyBox
                                                implicitWidth: Math.max(130, keyText.implicitWidth + 24)
                                                implicitHeight: 32
                                                radius: 8
                                                color: keyRow.listening ? Theme.accentSoft : Theme.ground
                                                border.color: keyRow.listening ? Theme.accent : Theme.lineStrong
                                                focus: keyRow.listening
                                                Text {
                                                    id: keyText
                                                    anchors.centerIn: parent
                                                    text: keyRow.listening ? qsTr("Press the keys...")
                                                          : (keyRow.modelData.keys.length > 0 ? keyRow.modelData.keys : qsTr("None"))
                                                    color: keyRow.listening ? Theme.accentText
                                                         : (keyRow.modelData.keys.length > 0 ? Theme.text : Theme.textFaint)
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                }
                                                TapHandler {
                                                    onTapped: {
                                                        shortcutCard.capturing = keyRow.modelData.id
                                                        keyBox.forceActiveFocus()
                                                    }
                                                }
                                                // The window's own shortcuts wait while a new one is typed.
                                                Keys.onShortcutOverride: (event) => {
                                                    if (keyRow.listening)
                                                        event.accepted = true
                                                }
                                                Keys.onPressed: (event) => {
                                                    if (!keyRow.listening)
                                                        return
                                                    event.accepted = true
                                                    if (event.key === Qt.Key_Escape) {
                                                        shortcutCard.capturing = -1
                                                    } else if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                                                        shortcutCard.capturing = -1
                                                        settings.clearShortcut(keyRow.modelData.id)
                                                    } else if (event.key !== Qt.Key_Control && event.key !== Qt.Key_Shift
                                                               && event.key !== Qt.Key_Alt && event.key !== Qt.Key_Meta) {
                                                        const id = keyRow.modelData.id
                                                        shortcutCard.capturing = -1
                                                        settings.setShortcut(id, event.key, event.modifiers)
                                                    }
                                                }
                                            }
                                            GhostButton {
                                                text: qsTr("Default")
                                                onClicked: settings.resetShortcut(keyRow.modelData.id)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // The levels (Graphics).
                Item {
                    visible: settings.levels.length > 0 && settings.search === ""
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
                            model: settings.levels
                            delegate: Item {
                                required property int index
                                required property var modelData
                                width: tabRow.implicitWidth + 8
                                height: tabs.height
                                Row {
                                    id: tabRow
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 8
                                    Text {
                                        text: modelData[0]
                                        color: index === settings.level ? Theme.text : tabArea.containsMouse ? Theme.textSoft : Theme.textMuted
                                        font.pixelSize: 15
                                        font.weight: index === settings.level ? Font.DemiBold : Font.Medium
                                    }
                                    Rectangle {
                                        radius: 9
                                        color: index === settings.level ? Theme.accentSoft : "#1b1b20"
                                        width: count.implicitWidth + 12
                                        height: 20
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: count
                                            anchors.centerIn: parent
                                            text: modelData[1]
                                            color: index === settings.level ? Theme.accentText : Theme.textFaint
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }
                                MouseArea {
                                    id: tabArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: settings.level = index
                                }
                            }
                        }
                    }
                    Rectangle {
                        readonly property Item target: tabRepeater.count > settings.level ? tabRepeater.itemAt(settings.level) : null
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

                // Recommended settings for this game, one by one.
                Rectangle {
                    id: recoCard
                    property bool open: false
                    visible: settings.reco.length > 0 && settings.search === "" && settings.level === 0
                    Layout.fillWidth: true
                    radius: 16
                    color: "#1a1630"
                    border.color: Theme.accentLine
                    implicitHeight: recoColumn.implicitHeight + 36
                    ColumnLayout {
                        id: recoColumn
                        x: 20
                        y: 18
                        width: parent.width - 40
                        spacing: 12
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14
                            Rectangle {
                                implicitWidth: 38
                                implicitHeight: 38
                                radius: 11
                                color: "#2b2640"
                                Icon {
                                    anchors.centerIn: parent
                                    d: Theme.icons.spark
                                    color: Theme.accentText
                                    size: 19
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: settings.recoTitle
                                    color: Theme.text
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    text: qsTr("Tested by Cervin. Keep the ones you want: untick the others.")
                                    color: "#b9b4cc"
                                    font.pixelSize: 13
                                }
                            }
                            Item { Layout.fillWidth: true }
                            GhostButton {
                                text: recoCard.open ? qsTr("Hide") : qsTr("See the %n setting(s)", "", settings.reco.length)
                                onClicked: recoCard.open = !recoCard.open
                            }
                        }
                        ColumnLayout {
                            visible: recoCard.open
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 6
                                spacing: 16
                                Item { implicitWidth: 22 }
                                Text { text: qsTr("Setting"); color: Theme.textFaint; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 220 }
                                Text { text: qsTr("Yours"); color: Theme.textFaint; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 170 }
                                Text { text: qsTr("Recommended"); color: Theme.textFaint; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 170 }
                                Text { text: qsTr("Why"); color: Theme.textFaint; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.fillWidth: true }
                            }
                            Repeater {
                                model: settings.reco
                                delegate: Rectangle {
                                    id: recoRow
                                    required property int index
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 44
                                    radius: 10
                                    color: rowArea.containsMouse ? "#221d38" : "transparent"
                                    opacity: modelData.picked ? 1 : 0.55
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        spacing: 16
                                        Rectangle {
                                            implicitWidth: 22
                                            implicitHeight: 22
                                            radius: 7
                                            color: recoRow.modelData.picked ? Theme.accent : "transparent"
                                            border.color: recoRow.modelData.picked ? Theme.accent : "#4a4560"
                                            border.width: 1.5
                                            Icon {
                                                anchors.centerIn: parent
                                                visible: recoRow.modelData.picked
                                                d: Theme.icons.check
                                                color: Theme.accentInk
                                                stroke: 2.4
                                                size: 15
                                            }
                                        }
                                        Text { text: recoRow.modelData.label; color: Theme.text; font.pixelSize: 14; font.weight: Font.Medium; Layout.preferredWidth: 220; elide: Text.ElideRight }
                                        Text { text: recoRow.modelData.yours; color: Theme.textMuted; font.pixelSize: 13; Layout.preferredWidth: 170; elide: Text.ElideRight }
                                        Text { text: recoRow.modelData.same ? qsTr("already set") : recoRow.modelData.recommended; color: recoRow.modelData.same ? Theme.textFaint : Theme.accentText; font.pixelSize: 13; font.weight: Font.DemiBold; Layout.preferredWidth: 170; elide: Text.ElideRight }
                                        Text { text: recoRow.modelData.why; color: "#b9b4cc"; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideRight }
                                    }
                                    MouseArea {
                                        id: rowArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: settings.togglePick(recoRow.index)
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 10
                                spacing: 10
                                Text {
                                    text: qsTr("Unticked settings stay as they are.")
                                    color: "#b9b4cc"
                                    font.pixelSize: 12
                                }
                                Item { Layout.fillWidth: true }
                                GhostButton { text: qsTr("Untick all"); onClicked: settings.pickNone() }
                                PrimaryButton {
                                    text: qsTr("Apply the selection (%1)").arg(settings.reco.filter((r) => r.picked).length)
                                    enabled: !settings.running
                                    onClicked: settings.applyRecommended()
                                }
                            }
                        }
                    }
                }

                // Presets (global graphics essentials).
                RowLayout {
                    visible: settings.scope === 0 && settings.category === 0 && settings.level === 0 && settings.search === ""
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: [[qsTr("Quality"), qsTr("The best picture, for big cards.")],
                                [qsTr("Balanced"), qsTr("Like the console, smooth and sharp.")],
                                [qsTr("Performance"), qsTr("Frame rate first.")],
                                [qsTr("Custom"), qsTr("Your own settings, below.")]]
                        delegate: Rectangle {
                            id: presetCard
                            required property int index
                            required property var modelData
                            readonly property bool active: index === settings.preset
                            Layout.fillWidth: true
                            implicitHeight: 86
                            radius: 14
                            color: active ? "#1a1630" : presetArea.containsMouse ? "#18181d" : Theme.surface
                            border.color: active ? Theme.accent : presetArea.containsMouse ? "#3a3a42" : "#24242a"
                            opacity: settings.running && index < 3 ? 0.5 : 1
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                            Column {
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 5
                                Text {
                                    text: presetCard.modelData[0]
                                    color: Theme.text
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    width: parent.width
                                    text: presetCard.modelData[1]
                                    color: presetCard.active ? "#b9b4cc" : Theme.textFaint
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                }
                            }
                            MouseArea {
                                id: presetArea
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: presetCard.index < 3 && !settings.running
                                cursorShape: Qt.PointingHandCursor
                                onClicked: settings.applyPreset(presetCard.index)
                            }
                        }
                    }
                }

                // The settings.
                Rectangle {
                    visible: settings.rows.length > 0
                    Layout.fillWidth: true
                    radius: 18
                    color: Theme.surface
                    border.color: Theme.line
                    implicitHeight: rows.implicitHeight + 16
                    Column {
                        id: rows
                        x: 8
                        y: 8
                        width: parent.width - 16
                        Repeater {
                            model: settings.rows
                            delegate: SettingRow {
                                id: settingRow
                                required property var modelData
                                width: rows.width
                                title: modelData.label
                                description: modelData.description
                                details: modelData.details
                                showOverride: modelData.perGame
                                overridden: modelData.overridden
                                enabled: modelData.enabled
                                opacity: modelData.enabled ? 1 : 0.5
                                onReset: settings.resetToGlobal(modelData.row)

                                Loader {
                                    sourceComponent: settingRow.modelData.kind === "bool" ? toggleControl
                                                   : settingRow.modelData.kind === "enum"
                                                     ? (settingRow.modelData.options.length <= 3 && settingRow.modelData.options.join("").length < 34 ? segControl : comboControl)
                                                   : settingRow.modelData.kind === "range" ? rangeControl
                                                   : numberControl
                                }
                                Component {
                                    id: toggleControl
                                    Toggle {
                                        checked: settingRow.modelData.current
                                        onToggled: (on) => settings.setValue(settingRow.modelData.row, on)
                                    }
                                }
                                Component {
                                    id: segControl
                                    Segmented {
                                        options: settingRow.modelData.options
                                        current: settingRow.modelData.current
                                        onPicked: (index) => settings.setValue(settingRow.modelData.row, index)
                                    }
                                }
                                Component {
                                    id: comboControl
                                    Combo {
                                        implicitWidth: 300
                                        model: settingRow.modelData.options
                                        currentIndex: settingRow.modelData.current
                                        onActivated: (index) => settings.setValue(settingRow.modelData.row, index)
                                    }
                                }
                                Component {
                                    id: rangeControl
                                    Row {
                                        spacing: 12
                                        Slider {
                                            id: slider
                                            width: 220
                                            anchors.verticalCenter: parent.verticalCenter
                                            from: settingRow.modelData.min
                                            to: settingRow.modelData.max
                                            stepSize: 1
                                            value: settingRow.modelData.current
                                            onPressedChanged: if (!pressed) settings.setValue(settingRow.modelData.row, Math.round(value))
                                        }
                                        Text {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: Math.round(slider.value) + (settingRow.modelData.percent ? " %" : "")
                                            color: Theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }
                                Component {
                                    id: numberControl
                                    SpinBox {
                                        from: -999999
                                        to: 999999
                                        editable: true
                                        value: settingRow.modelData.current
                                        onValueModified: settings.setValue(settingRow.modelData.row, value)
                                    }
                                }
                            }
                        }
                    }
                }
                Text {
                    visible: settings.rows.length === 0 && Object.keys(settings.extra).length === 0
                    text: qsTr("No setting matches.")
                    color: Theme.textFaint
                    font.pixelSize: 14
                }
            }
        }
    }
}
