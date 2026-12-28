// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One player's controls in Qt Quick (owner 2026-12-06: "refais la manette"): the controller and
// the device on top with the live preview, then every button by part, each a chip to click and
// press. `controller` is the C++ side (FritchiiUi::QuickControllerBridge) over the classic page.
Rectangle {
    id: view
    color: Theme.ground
    readonly property var s: controller.state
    // Escape goes back to Settings (while a button waits for an input it only stops that).
    focus: true
    Keys.onEscapePressed: if (!view.s.waiting) controller.cancel()

    component Card: Rectangle {
        default property alias content: inner.data
        property string heading: ""
        property string note: ""
        radius: 18
        color: Theme.surface
        border.color: Theme.line
        implicitHeight: inner.implicitHeight + 36
        ColumnLayout {
            id: inner
            x: 20
            y: 16
            width: parent.width - 40
            spacing: 10
            Text {
                text: heading
                visible: heading !== ""
                color: Theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Text {
                text: note
                visible: note !== ""
                Layout.fillWidth: true
                color: Theme.textFaint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }

    // A button of the controller and what it is mapped to: click, then press.
    component MapChip: RowLayout {
        id: chip
        property var entry: ({})
        Layout.fillWidth: true
        spacing: 12
        opacity: entry.enabled ? 1 : 0.45
        Text {
            text: chip.entry.label
            color: Theme.textSoft
            font.pixelSize: 14
            font.weight: Font.Medium
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        Rectangle {
            Layout.preferredWidth: 200
            implicitHeight: 36
            radius: 10
            color: chip.entry.waiting ? Theme.accentSoft : chipArea.containsMouse ? "#25252c" : Theme.ground
            border.color: chip.entry.waiting ? Theme.accent : chipArea.containsMouse ? "#3a3f47" : "#24272c"
            border.width: chip.entry.waiting ? 1.5 : 1
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                verticalAlignment: Text.AlignVCenter
                text: chip.entry.waiting ? qsTr("Press...") : chip.entry.text !== "" ? chip.entry.text : qsTr("Not set")
                color: chip.entry.waiting ? Theme.accentText : chip.entry.text !== "" ? Theme.text : Theme.textFaint
                font.pixelSize: 13
                font.weight: chip.entry.text !== "" ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
            MouseArea {
                id: chipArea
                anchors.fill: parent
                hoverEnabled: true
                enabled: chip.entry.enabled && !view.s.waiting
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: (mouse) => mouse.button === Qt.RightButton ? controller.menu(chip.entry.id) : controller.map(chip.entry.id)
                ToolTip.visible: containsMouse
                ToolTip.delay: 600
                ToolTip.text: qsTr("Click, then press the button you want. Right-click: clear, invert, turbo...")
            }
        }
    }

    // A slider with its value in percent.
    component PercentSlider: RowLayout {
        id: percent
        property string label: ""
        property int value: 0
        property int from: 0
        property int to: 100
        signal moved(int value)
        Layout.fillWidth: true
        spacing: 12
        Text {
            text: percent.label
            color: Theme.textSoft
            font.pixelSize: 13
            Layout.preferredWidth: 150
        }
        Slider {
            id: slider
            Layout.fillWidth: true
            from: percent.from
            to: percent.to
            stepSize: 1
            value: percent.value
            onPressedChanged: if (!pressed) percent.moved(Math.round(value))
        }
        Text {
            text: Math.round(slider.value) + " %"
            color: Theme.text
            font.pixelSize: 13
            font.weight: Font.DemiBold
            Layout.preferredWidth: 48
            horizontalAlignment: Text.AlignRight
        }
    }

    function placePreview() {
        if (!previewHolder.visible) {
            controller.setPreviewRect(0, 0, 0, 0)
            return
        }
        const p = previewHolder.mapToItem(view, 0, 0)
        const inside = p.y >= 0 && p.y + previewHolder.height <= bottomBar.y - (waitBanner.visible ? waitBanner.height + 12 : 0)
        if (inside)
            controller.setPreviewRect(p.x, p.y, previewHolder.width, previewHolder.height)
        else
            controller.setPreviewRect(0, 0, 0, 0)
    }

    Flickable {
        id: flick
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bottomBar.top
        contentHeight: column.implicitHeight + 48
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        onContentYChanged: view.placePreview()

        ColumnLayout {
            id: column
            x: 40
            y: 24
            width: flick.width - 80
            spacing: 20

            // Back, the player, Connected.
            RowLayout {
                Layout.fillWidth: true
                spacing: 18
                GhostButton { text: "‹  " + qsTr("Settings"); onClicked: controller.cancel() }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("Player %1").arg(controller.player + 1)
                        color: Theme.text
                        font.pixelSize: 28
                        font.weight: Font.Bold
                        font.letterSpacing: -0.4
                    }
                    Text {
                        text: qsTr("Choose the controller, then click a button below and press the one you want.")
                        color: Theme.textMuted
                        font.pixelSize: 14
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                }
                Row {
                    visible: view.s.connectable === true
                    spacing: 10
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: view.s.connected ? qsTr("Connected") : qsTr("Not connected")
                        color: view.s.connected ? Theme.good : Theme.textFaint
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: view.s.connected === true
                        onToggled: (on) => controller.setConnected(on)
                    }
                }
            }

            // The controller, the device, the profiles; the live preview beside them.
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 16
                    Card {
                        Layout.fillWidth: true
                        heading: qsTr("Controller")
                        note: qsTr("What the game sees: a Pro Controller, Joy-Con, or the console in handheld mode.")
                        Combo {
                            Layout.fillWidth: true
                            model: view.s.types || []
                            currentIndex: view.s.type !== undefined ? view.s.type : -1
                            onActivated: (index) => controller.setType(index)
                        }
                    }
                    Card {
                        Layout.fillWidth: true
                        heading: qsTr("Input device")
                        note: qsTr("Picking a controller here maps all its buttons at once.")
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Combo {
                                Layout.fillWidth: true
                                model: view.s.devices || []
                                currentIndex: view.s.device !== undefined ? view.s.device : -1
                                onActivated: (index) => controller.setDevice(index)
                                onPressedChanged: if (pressed) controller.refreshDevices()
                            }
                            GhostButton { text: qsTr("Refresh"); onClicked: controller.refreshDevices() }
                        }
                    }
                    Card {
                        Layout.fillWidth: true
                        heading: qsTr("Profiles")
                        note: qsTr("Keep a mapping under a name and load it for any player.")
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Combo {
                                Layout.fillWidth: true
                                model: view.s.profiles || []
                                currentIndex: view.s.profile !== undefined ? view.s.profile : -1
                                onActivated: (index) => controller.setProfile(index)
                            }
                            GhostButton { text: qsTr("New"); onClicked: controller.newProfile() }
                            GhostButton { text: qsTr("Save"); onClicked: controller.saveProfile() }
                            GhostButton { text: qsTr("Delete"); onClicked: controller.deleteProfile() }
                        }
                    }
                }
                Card {
                    Layout.preferredWidth: 480
                    Layout.maximumWidth: 480
                    Layout.fillHeight: true
                    heading: qsTr("Live preview")
                    note: qsTr("Press your controller's buttons: they light up here.")
                    Item {
                        id: previewHolder
                        Layout.fillWidth: true
                        Layout.preferredHeight: 290
                        onWidthChanged: view.placePreview()
                        onHeightChanged: view.placePreview()
                        onYChanged: view.placePreview()
                    }
                }
            }

            // The buttons, by part.
            GridLayout {
                id: grid
                Layout.fillWidth: true
                columns: column.width > 1200 ? 3 : 2
                columnSpacing: 16
                rowSpacing: 16
                Repeater {
                    model: view.s.groups || []
                    delegate: Card {
                        id: groupCard
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: 1
                        heading: modelData.title
                        Repeater {
                            model: groupCard.modelData.buttons
                            delegate: MapChip {
                                required property var modelData
                                entry: modelData
                            }
                        }
                        PercentSlider {
                            visible: groupCard.modelData.deadzone !== undefined
                            label: qsTr("Deadzone")
                            value: groupCard.modelData.deadzone !== undefined ? groupCard.modelData.deadzone : 0
                            onMoved: (value) => controller.setStickValue(groupCard.modelData.stick, 0, value)
                        }
                        PercentSlider {
                            visible: groupCard.modelData.modifierScale !== undefined
                            label: qsTr("Modifier range")
                            value: groupCard.modelData.modifierScale !== undefined ? groupCard.modelData.modifierScale : 0
                            onMoved: (value) => controller.setStickValue(groupCard.modelData.stick, 1, value)
                        }
                        PercentSlider {
                            visible: groupCard.modelData.range !== undefined
                            label: qsTr("Range")
                            from: groupCard.modelData.rangeMin !== undefined ? groupCard.modelData.rangeMin : 0
                            to: groupCard.modelData.rangeMax !== undefined ? groupCard.modelData.rangeMax : 100
                            value: groupCard.modelData.range !== undefined ? groupCard.modelData.range : 0
                            onMoved: (value) => controller.setStickValue(groupCard.modelData.stick, 2, value)
                        }
                    }
                }
            }

            GhostButton {
                visible: view.s.mousePanning === true
                text: qsTr("Mouse panning...")
                onClicked: controller.mousePanning()
            }
        }
    }

    // Waiting for an input.
    Rectangle {
        id: waitBanner
        visible: view.s.waiting === true
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: bottomBar.top
        anchors.bottomMargin: 12
        width: Math.min(parent.width - 80, waitText.implicitWidth + 48)
        height: 48
        radius: 14
        color: Theme.accentSoft
        border.color: Theme.accent
        onVisibleChanged: view.placePreview()
        Text {
            id: waitText
            anchors.centerIn: parent
            text: qsTr("Press the button, or move the stick, you want. Escape cancels.")
            color: Theme.accentText
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
    }

    // Defaults and Clear on the left, Cancel and Save on the right.
    Rectangle {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 72
        color: Theme.ground
        Rectangle { width: parent.width; height: 1; color: Theme.line }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 40
            anchors.rightMargin: 40
            spacing: 10
            GhostButton { text: qsTr("Defaults"); onClicked: controller.defaults() }
            GhostButton { text: qsTr("Clear all"); onClicked: controller.clearAll() }
            Item { Layout.fillWidth: true }
            GhostButton { text: qsTr("Cancel"); onClicked: controller.cancel() }
            PrimaryButton { text: qsTr("Save"); onClicked: controller.save() }
        }
    }

    onWidthChanged: placePreview()
    onHeightChanged: placePreview()
    Component.onCompleted: Qt.callLater(placePreview)
    Connections {
        target: controller
        function onChanged() { Qt.callLater(view.placePreview) }
    }
}
