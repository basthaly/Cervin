// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// The rail's Help and Menu panels (owner 2026-11-30). `panel` is the C++ side
// (FritchiiUi::QuickMenuPopup): the classic menus' names (sections), the shown menu's entries,
// and the submenu opened in place (trail).
Rectangle {
    id: root
    readonly property bool split: panel.sections.length > 0
    property int selected: -1

    implicitWidth: split ? 660 : 340
    implicitHeight: split ? 600 : head.height + column.implicitHeight + 20
    radius: 16
    color: Theme.surface
    border.color: Theme.lineStrong
    focus: true

    Connections {
        target: panel
        function onChanged() { root.selected = -1 }
    }

    function step(delta) {
        const list = panel.entries
        let i = selected
        for (let n = 0; n < list.length; ++n) {
            i = (i + delta + list.length) % list.length
            if (list[i].kind === "action" || list[i].kind === "menu") {
                if (list[i].enabled) {
                    selected = i
                    return
                }
            }
        }
    }

    Keys.onEscapePressed: panel.trail.length > 0 ? panel.back() : panel.dismiss()
    Keys.onUpPressed: step(-1)
    Keys.onDownPressed: step(1)
    Keys.onLeftPressed: {
        if (panel.trail.length > 0)
            panel.back()
        else if (split)
            panel.select((panel.current - 1 + panel.sections.length) % panel.sections.length)
    }
    Keys.onRightPressed: {
        if (selected >= 0 && panel.entries[selected].kind === "menu")
            panel.activate(panel.entries[selected].id)
        else if (split)
            panel.select((panel.current + 1) % panel.sections.length)
    }
    Keys.onReturnPressed: if (selected >= 0) panel.activate(panel.entries[selected].id)
    Keys.onEnterPressed: if (selected >= 0) panel.activate(panel.entries[selected].id)

    // The menus' names, left (the Menu button only).
    Rectangle {
        id: side
        visible: root.split
        x: 1
        y: 1
        width: 210
        height: parent.height - 2
        radius: 15
        color: "#121216"
        Rectangle {
            anchors.right: parent.right
            width: 16
            height: parent.height
            color: parent.color
        }
        Column {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            Text {
                text: qsTr("Menu")
                color: Theme.textFaint
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.capitalization: Font.AllUppercase
                leftPadding: 10
                topPadding: 6
                bottomPadding: 8
            }
            Repeater {
                model: panel.sections
                delegate: Rectangle {
                    id: sectionRow
                    required property var modelData
                    required property int index
                    readonly property bool on: index === panel.current
                    width: parent.width
                    height: 44
                    radius: 10
                    color: on ? Theme.accentSoft : (sectionHover.hovered ? "#1b1b21" : "transparent")
                    border.color: on ? Theme.accentLine : "transparent"
                    HoverHandler {
                        id: sectionHover
                        cursorShape: Qt.PointingHandCursor
                        onHoveredChanged: if (hovered) hoverTimer.restart()
                    }
                    // Hovering a name a moment shows its menu, as a menu bar does.
                    Timer {
                        id: hoverTimer
                        interval: 120
                        onTriggered: if (sectionHover.hovered) panel.select(sectionRow.index)
                    }
                    TapHandler { onTapped: panel.select(sectionRow.index) }
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 12
                        spacing: 12
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            d: Theme.icons[sectionRow.modelData.icon] || ""
                            size: 18
                            color: sectionRow.on ? Theme.accentText : Theme.textMuted
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: sectionRow.modelData.title
                            color: sectionRow.on ? Theme.text : Theme.textSoft
                            font.pixelSize: 14
                            font.weight: sectionRow.on ? Font.DemiBold : Font.Normal
                        }
                    }
                }
            }
        }
    }

    // The shown menu's entries.
    Item {
        id: main
        anchors.fill: parent
        anchors.leftMargin: root.split ? side.width + 1 : 0

        Item {
            id: head
            width: parent.width
            height: 54
            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: 12
                spacing: 6
                // Back out of a submenu.
                Rectangle {
                    visible: panel.trail.length > 0
                    width: 30
                    height: 30
                    radius: 8
                    anchors.verticalCenter: parent.verticalCenter
                    color: backHover.hovered ? Theme.raised : "transparent"
                    HoverHandler { id: backHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: panel.back() }
                    Icon {
                        anchors.centerIn: parent
                        d: Theme.icons.back
                        size: 18
                        color: Theme.textSoft
                    }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: panel.trail.length > 0 ? 0 : 8
                    text: panel.trail.length > 0 ? panel.trail
                          : (root.split ? (panel.sections[panel.current] ? panel.sections[panel.current].title : "")
                                        : qsTr("Help"))
                    color: Theme.text
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
            }
            Rectangle {
                anchors.bottom: parent.bottom
                x: 12
                width: parent.width - 24
                height: 1
                color: Theme.line
            }
        }

        Flickable {
            anchors.top: head.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            contentHeight: column.implicitHeight + 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Column {
                id: column
                y: 8
                x: 8
                width: parent.width - 16
                spacing: 2
                Repeater {
                    model: panel.entries
                    delegate: Loader {
                        required property var modelData
                        required property int index
                        width: column.width
                        sourceComponent: modelData.kind === "separator" ? separator
                                         : modelData.kind === "empty" ? empty : entry

                        Component {
                            id: separator
                            Item {
                                implicitHeight: 13
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: parent.width - 16
                                    height: 1
                                    color: Theme.line
                                }
                            }
                        }
                        Component {
                            id: empty
                            Text {
                                text: modelData.text
                                color: Theme.textFaint
                                font.pixelSize: 13
                                padding: 12
                            }
                        }
                        Component {
                            id: entry
                            Rectangle {
                                id: row
                                readonly property bool lit: index === root.selected || rowHover.hovered
                                implicitHeight: 40
                                radius: 9
                                opacity: modelData.enabled ? 1 : 0.4
                                color: lit && modelData.enabled ? Theme.raised : "transparent"
                                HoverHandler {
                                    id: rowHover
                                    enabled: modelData.enabled
                                    cursorShape: Qt.PointingHandCursor
                                }
                                TapHandler {
                                    enabled: modelData.enabled
                                    onTapped: panel.activate(modelData.id)
                                }
                                // A check for the options that switch on and off.
                                Rectangle {
                                    id: tick
                                    visible: modelData.checkable
                                    x: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 18
                                    height: 18
                                    radius: 5
                                    color: modelData.checked ? Theme.accent : "transparent"
                                    border.color: modelData.checked ? Theme.accent : Theme.lineStrong
                                    border.width: 1.5
                                    Icon {
                                        anchors.centerIn: parent
                                        visible: modelData.checked
                                        d: Theme.icons.check
                                        size: 14
                                        stroke: 2.4
                                        color: Theme.accentInk
                                    }
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: modelData.checkable ? 38 : 12
                                    anchors.right: tail.left
                                    anchors.rightMargin: 10
                                    text: modelData.text
                                    color: row.lit ? Theme.text : Theme.textSoft
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                }
                                Row {
                                    id: tail
                                    anchors.right: parent.right
                                    anchors.rightMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 6
                                    Rectangle {
                                        visible: modelData.shortcut.length > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: keyText.implicitWidth + 12
                                        height: 22
                                        radius: 6
                                        color: "#1b1b21"
                                        border.color: Theme.line
                                        Text {
                                            id: keyText
                                            anchors.centerIn: parent
                                            text: modelData.shortcut
                                            color: Theme.textFaint
                                            font.pixelSize: 11
                                        }
                                    }
                                    Icon {
                                        visible: modelData.kind === "menu"
                                        anchors.verticalCenter: parent.verticalCenter
                                        d: Theme.icons.next
                                        size: 16
                                        color: Theme.textFaint
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
