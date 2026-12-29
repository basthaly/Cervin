// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Cervin's home screen in Qt Quick (owner 2026-11-30; redrawn 2026-12-27 after the "nouvel
// accueil" mockup): the chosen game fills the top with its picture, its name and Play; the library
// is under it. `home` is the C++ side (FritchiiUi::QuickHomeBridge), `rail` the bar's.
Rectangle {
    id: view
    color: Theme.ground
    property int tab: 0   // 0 all, 1 played, 2 favourites
    property bool photosOpen: false
    property bool quickOpen: false
    property bool settled: false  // the game list had time to load
    readonly property var game: home.hero
    readonly property bool empty: home.games.length === 0
    readonly property real side: nav.side
    readonly property real topHeight: Math.max(500, Math.min(860, height * 0.74))

    Timer { interval: 2500; running: true; onTriggered: view.settled = true }

    function shown() {
        const query = search.text.trim().toLowerCase()
        let list = home.games.filter((game) => {
            if (query !== "" && game.title.toLowerCase().indexOf(query) < 0) return false
            if (view.tab === 1 && game.seconds <= 0) return false
            if (view.tab === 2 && !game.favorite) return false
            return true
        })
        if (view.tab === 1) {
            list.sort((a, b) => b.seconds - a.seconds)
        }
        return list
    }
    // The arrows go from game to game, in the order shown.
    function step(delta) {
        const list = shown()
        if (list.length === 0) return
        const at = list.findIndex((entry) => entry.path === game.path)
        home.select(list[Math.max(0, Math.min(list.length - 1, at + delta))].path)
    }

    focus: true
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onReturnPressed: home.play(game.path || "")
    Keys.onEnterPressed: home.play(game.path || "")
    Keys.onEscapePressed: { quickOpen = false; photosOpen = false }
    Shortcut { sequences: [StandardKey.Find]; onActivated: search.forceActiveFocus() }

    Connections {
        target: home
        function onPhotosRequested() { view.photosOpen = true }
        function onNotice(text) { toast.show(text) }
    }

    component GlassButton: Rectangle {
        id: glass
        property string text: ""
        property string icon: ""
        property string tailIcon: ""
        property string name: text
        property bool main: false
        property bool lit: false
        signal clicked()
        height: 50
        width: text === "" ? 50 : content.implicitWidth + (main ? 50 : 40)
        radius: 13
        color: main ? (glassArea.containsMouse ? "#ffffff" : Theme.text)
                    : (glassArea.containsMouse || lit ? "#38ffffff" : "#20ffffff")
        scale: glassArea.pressed ? 0.98 : 1
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: 90 } }
        Accessible.role: Accessible.Button
        Accessible.name: name
        Row {
            id: content
            anchors.centerIn: parent
            spacing: 10
            Icon {
                visible: glass.icon !== ""
                anchors.verticalCenter: parent.verticalCenter
                d: glass.icon !== "" ? Theme.icons[glass.icon] : ""
                size: glass.icon === "dots" ? 22 : 18
                stroke: glass.icon === "dots" ? 3 : 1.8
                fill: glass.main ? Theme.accentInk : "transparent"
                color: glass.main ? Theme.accentInk : Theme.text
            }
            Text {
                visible: glass.text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: glass.text
                color: glass.main ? Theme.accentInk : Theme.text
                font.pixelSize: 15
                font.weight: Font.Medium
            }
            Icon {
                visible: glass.tailIcon !== ""
                anchors.verticalCenter: parent.verticalCenter
                d: glass.tailIcon !== "" ? Theme.icons[glass.tailIcon] : ""
                size: 16
                color: Theme.text
                rotation: glass.lit ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: 160 } }
            }
        }
        MouseArea {
            id: glassArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { view.forceActiveFocus(); glass.clicked() }
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: library.y + library.implicitHeight + 48
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        // The game's picture, fading into the ground; a new one fades in over the last.
        Item {
            id: picture
            width: flick.width
            height: view.topHeight
            clip: true
            property int front: 0
            readonly property string wanted: view.game.background || "image://cervin/peak/0"
            readonly property real position: photos.sliding ? photos.slide
                                             : view.game.position === undefined ? 12 : view.game.position
            // Two layers: the one in front shows once its picture is there.
            onWantedChanged: turn()
            Component.onCompleted: turn()
            function turn() {
                const now = front === 0 ? first : second
                if (now.source.toString() === wanted) return
                const next = front === 0 ? second : first
                next.opacity = 0
                front = 1 - front
                next.source = wanted
                show(next)
            }
            function show(layer) {
                if (layer.ready && layer === (front === 0 ? first : second)) {
                    fade.stop()
                    fade.target = layer
                    fade.start()
                }
            }
            NumberAnimation { id: fade; property: "opacity"; to: 1; duration: 380 }
            Backdrop {
                id: first
                anchors.fill: parent
                z: picture.front === 0 ? 1 : 0
                onReadyChanged: picture.show(first)
                Binding on position { when: picture.front === 0; value: picture.position; restoreMode: Binding.RestoreNone }
            }
            Backdrop {
                id: second
                anchors.fill: parent
                z: picture.front === 1 ? 1 : 0
                onReadyChanged: picture.show(second)
                Binding on position { when: picture.front === 1; value: picture.position; restoreMode: Binding.RestoreNone }
            }
            Rectangle {
                z: 2
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#d90c0d0f" }
                    GradientStop { position: 0.34; color: "#8c0c0d0f" }
                    GradientStop { position: 0.66; color: "#000c0d0f" }
                }
            }
            Rectangle {
                z: 2
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: "#a60c0d0f" }
                    GradientStop { position: 0.17; color: "#000c0d0f" }
                    GradientStop { position: 0.38; color: "#000c0d0f" }
                    GradientStop { position: 0.74; color: "#d00c0d0f" }
                    GradientStop { position: 0.96; color: "#ff0c0d0f" }
                }
            }
        }
        DropArea {
            id: backgroundDrop
            width: flick.width
            height: library.y
            enabled: !view.empty
            keys: ["text/uri-list"]
            onDropped: (event) => { event.accept(); home.dropPhotos(view.game.path, "background", event.urls.map((url) => url.toString())) }
        }

        // The chosen game.
        Column {
            id: hero
            x: view.side
            y: view.topHeight - 190 - height
            width: flick.width - 2 * view.side
            Text {
                id: title
                width: Math.min(parent.width, font.pixelSize * 9.6)
                text: view.empty ? "Cervin" : (view.game.title || "")
                color: Theme.text
                font.pixelSize: Math.round(Math.max(34, Math.min(72, view.width * 0.044)))
                font.weight: Font.Medium
                font.letterSpacing: -font.pixelSize * 0.035
                lineHeight: 0.92
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                topPadding: 10
                bottomPadding: 24
                text: view.empty ? (view.settled ? home.summary : "") : (view.game.meta || "")
                color: "#d6d9dd"
                font.pixelSize: 15
                elide: Text.ElideRight
            }
            Row {
                id: actions
                spacing: 10
                GlassButton {
                    visible: view.empty && view.settled
                    main: true
                    text: qsTr("Add games")
                    onClicked: home.addGames()
                }
                GlassButton {
                    visible: !view.empty
                    main: true
                    text: qsTr("Play")
                    icon: "play"
                    onClicked: home.play(view.game.path)
                }
                GlassButton {
                    id: quickButton
                    visible: !view.empty && home.heroChoices.length >= 2
                    text: view.game.label || ""
                    tailIcon: "chevron"
                    lit: view.quickOpen
                    onClicked: view.quickOpen = !view.quickOpen
                }
                // In plain sight (owner 2026-12-29: hidden in the quick settings, nobody found them).
                GlassButton {
                    visible: !view.empty
                    text: qsTr("Game settings")
                    icon: "sliders"
                    onClicked: { view.quickOpen = false; home.openGame(view.game.path) }
                }
                GlassButton {
                    visible: !view.empty
                    text: qsTr("Photos")
                    icon: "image"
                    onClicked: { view.quickOpen = false; view.photosOpen = true }
                }
                GlassButton {
                    visible: !view.empty
                    icon: "dots"
                    name: qsTr("More")
                    onClicked: home.showMenu(view.game.path)
                }
            }
        }

        // The library.
        ColumnLayout {
            id: library
            visible: !view.empty
            x: view.side
            y: view.topHeight - 190 + Math.max(30, Math.min(56, view.height * 0.05))
            width: flick.width - 2 * view.side
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 22
                Repeater {
                    model: [qsTr("All"), qsTr("Played"), qsTr("Favorites")]
                    delegate: Text {
                        required property int index
                        required property string modelData
                        text: modelData
                        color: view.tab === index ? Theme.text : tabArea.containsMouse ? Theme.textSoft : Theme.textFaint
                        font.pixelSize: 15
                        font.weight: Font.Medium
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData
                        MouseArea {
                            id: tabArea
                            anchors.fill: parent
                            anchors.margins: -10
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { view.forceActiveFocus(); view.tab = index }
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: home.summary
                    color: Theme.textFaint
                    font.pixelSize: 14
                }
                // The classic list, with its columns (size, type, add-ons).
                Text {
                    visible: home.list
                    text: qsTr("Detailed list")
                    color: detailArea.containsMouse ? Theme.text : Theme.textSoft
                    font.pixelSize: 14
                    font.underline: detailArea.containsMouse
                    MouseArea {
                        id: detailArea
                        anchors.fill: parent
                        anchors.margins: -8
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: home.showList()
                    }
                }
                Rectangle {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    Layout.leftMargin: -10
                    Layout.rightMargin: -11
                    radius: 11
                    color: listArea.containsMouse ? "#1fffffff" : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: home.list ? qsTr("Show as covers") : qsTr("Show as a list")
                    Icon {
                        anchors.centerIn: parent
                        d: home.list ? Theme.icons.grid : Theme.icons.list
                        size: 18
                        color: Theme.textSoft
                    }
                    MouseArea {
                        id: listArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: home.list = !home.list
                    }
                }
            }

            Flow {
                id: grid
                Layout.fillWidth: true
                Layout.leftMargin: home.list ? -12 : 0
                Layout.rightMargin: home.list ? -12 : 0
                readonly property real gap: Math.max(14, Math.min(26, view.width * 0.014))
                readonly property real least: Math.max(136, Math.min(214, view.width * 0.114))
                readonly property int columns: Math.max(1, Math.floor((width + gap) / (least + gap)))
                readonly property real cell: home.list ? width : Math.floor((width - gap * (columns - 1)) / columns)
                readonly property var shown: view.shown()
                spacing: home.list ? 2 : gap
                Repeater {
                    model: grid.shown
                    delegate: GameCover {
                        required property var modelData
                        width: grid.cell
                        row: home.list
                        name: modelData.title
                        artTitle: modelData.art
                        cover: modelData.cover
                        meta: modelData.tags !== "" ? modelData.tags + " · " + modelData.time : modelData.time
                        selected: modelData.path === view.game.path
                        onClicked: { view.forceActiveFocus(); view.quickOpen = false; home.select(modelData.path) }
                        onDoubleClicked: home.play(modelData.path)
                        onMenuRequested: { home.select(modelData.path); home.showMenu(modelData.path) }
                        onDropped: (urls) => home.dropPhotos(modelData.path, "cover", urls)
                    }
                }
                Item {
                    visible: view.tab === 0 && search.text.trim() === ""
                    width: grid.cell
                    height: home.list ? 70 : width + 58
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Add games")
                    Rectangle {
                        id: addArt
                        x: home.list ? 12 : 0
                        y: home.list ? 9 : 0
                        width: home.list ? 52 : parent.width
                        height: width
                        radius: home.list ? 10 : 16
                        color: addArea.containsMouse ? Theme.raised : Theme.surface
                        Behavior on color { ColorAnimation { duration: Theme.fast } }
                        Icon {
                            anchors.centerIn: parent
                            d: Theme.icons.plus
                            size: 20
                            color: addArea.containsMouse ? Theme.text : Theme.textSoft
                        }
                    }
                    Text {
                        x: home.list ? 80 : 0
                        y: home.list ? (parent.height - height) / 2 : addArt.height + 12
                        text: qsTr("Add games")
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }
                    MouseArea {
                        id: addArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: home.addGames()
                    }
                }
            }
            Text {
                visible: grid.shown.length === 0
                text: view.tab === 2 && search.text.trim() === ""
                      ? qsTr("No favourite yet. Right click a game to add one.")
                      : qsTr("No game matches.")
                color: Theme.textSoft
                font.pixelSize: 15
            }
        }

        // The game's quick settings, over its button. Anywhere else closes them.
        MouseArea {
            visible: view.quickOpen
            width: flick.width
            height: Math.max(flick.contentHeight, flick.height)
            onClicked: view.quickOpen = false
        }
        Rectangle {
            id: quick
            visible: view.quickOpen && home.heroChoices.length >= 2
            width: Math.min(400, flick.width - 2 * view.side)
            height: quickColumn.implicitHeight + 28
            x: Math.min(view.side + quickButton.x, flick.width - view.side - width)
            y: hero.y + actions.y - height - 12
            radius: 16
            color: Theme.surface
            border.color: Theme.line
            MouseArea { anchors.fill: parent }
            ColumnLayout {
                id: quickColumn
                x: 18
                y: 18
                width: parent.width - 36
                spacing: 8
                Text {
                    visible: home.running
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    text: qsTr("A game is running: close it to change this.")
                    color: Theme.textFaint
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
                Text {
                    text: home.heroChoices.length > 0 ? home.heroChoices[0].label : ""
                    color: Theme.textSoft
                    font.pixelSize: 14
                }
                Segmented {
                    enabled: !home.running
                    opacity: enabled ? 1 : 0.5
                    options: home.heroChoices.length > 0
                             ? home.heroChoices[0].options.map((text) => text.split(" (")[0]) : []
                    current: home.heroChoices.length > 0 ? home.heroChoices[0].current : 0
                    onPicked: (index) => home.setHeroChoice(home.heroChoices[0].choice, index)
                }
                Text {
                    Layout.topMargin: 8
                    text: home.heroChoices.length > 1 ? home.heroChoices[1].label : ""
                    color: Theme.textSoft
                    font.pixelSize: 14
                }
                Combo {
                    Layout.fillWidth: true
                    enabled: !home.running
                    opacity: enabled ? 1 : 0.5
                    model: home.heroChoices.length > 1 ? home.heroChoices[1].options : []
                    currentIndex: home.heroChoices.length > 1 ? home.heroChoices[1].current : 0
                    onActivated: (index) => home.setHeroChoice(home.heroChoices[1].choice, index)
                }
                Rectangle {
                    Layout.topMargin: 6
                    Layout.leftMargin: -8
                    Layout.rightMargin: -8
                    Layout.fillWidth: true
                    implicitHeight: 42
                    radius: 10
                    color: allArea.containsMouse ? Theme.raised : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: allText.text
                    Text {
                        id: allText
                        x: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("All this game's settings")
                        color: Theme.text
                        font.pixelSize: 15
                    }
                    Icon {
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        d: Theme.icons.next
                        size: 16
                        color: Theme.textSoft
                    }
                    MouseArea {
                        id: allArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { view.quickOpen = false; home.openGame(view.game.path) }
                    }
                }
            }
        }
    }

    // The bar, over the picture; on the ground once the page scrolls under it.
    Rectangle {
        width: parent.width
        height: nav.height
        color: Theme.ground
        opacity: Math.min(0.94, flick.contentY / 80)
    }
    TopNav {
        id: nav
        width: parent.width
        height: implicitHeight
        TextField {
            id: search
            // Not by the window handing the focus back (the cursor jumped into it on the way home).
            focusPolicy: Qt.ClickFocus
            visible: !view.empty
            implicitWidth: Math.max(150, Math.min(260, view.width * 0.3))
            implicitHeight: 44
            leftPadding: 42
            rightPadding: 12
            placeholderText: qsTr("Search a game")
            placeholderTextColor: Theme.textSoft
            color: Theme.text
            selectionColor: Theme.accentLine
            font.pixelSize: 15
            Keys.onEscapePressed: { text = ""; view.forceActiveFocus() }
            background: Rectangle {
                radius: 12
                color: "#800c0d0f"
                border.width: search.activeFocus ? 2 : 1
                border.color: search.activeFocus ? "#ffffff" : "#26ffffff"
                Icon {
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    d: Theme.icons.search
                    color: Theme.textSoft
                    size: 17
                }
            }
        }
    }

    // Where a dropped picture goes.
    Rectangle {
        visible: backgroundDrop.containsDrag
        x: 16
        y: 16 - flick.contentY
        width: parent.width - 32
        height: library.y - 32
        radius: 18
        color: "#b80c0d0f"
        border.width: 2
        border.color: "#ffffff"
        Text {
            anchors.centerIn: parent
            text: qsTr("Change the background")
            color: "#ffffff"
            font.pixelSize: 17
            font.weight: Font.Medium
        }
    }

    PhotosPanel {
        id: photos
        width: Math.min(420, view.width)
        height: view.height
        open: view.photosOpen && !view.empty
        onClosed: { view.photosOpen = false; view.forceActiveFocus() }
    }

    Rectangle {
        id: toast
        function show(text) {
            toastText.text = text
            opacity = 1
            toastTimer.restart()
        }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 26
        width: Math.min(view.width - 32, toastText.implicitWidth + 36)
        height: 44
        radius: 12
        color: Theme.text
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 160 } }
        Timer { id: toastTimer; interval: 2800; onTriggered: toast.opacity = 0 }
        Text {
            id: toastText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 24)
            color: Theme.accentInk
            font.pixelSize: 15
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
    }
}
