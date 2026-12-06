// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// One setting: its name, what it does, what it costs, and its control on the right.
// "Own to this game" shows when the game overrides it, with a way back to the global value.
// "Details" opens what the setting does, what it changes in game and what each choice does
// (owner 2026-12-06: "je regarde la VSync et je n'ai aucune idée de ce que cela change").
Rectangle {
    id: row
    property string title: ""
    property string description: ""
    property string details: ""
    property string gain: ""
    property string cost: ""
    property bool overridden: false
    property bool showOverride: false
    // what, effect, reco, chips [{kind, text}], choices [{label, text, current}]: see
    // QuickSettingsBridge::AddGuide. Empty when there is nothing more to say.
    property var guide: null
    // The control cannot change now (a game is running): the details still open.
    property bool locked: false
    property bool expanded: false
    readonly property bool hasMore: details !== "" || (guide !== null && guide !== undefined
        && ((guide.what || "") !== "" || (guide.choices || []).length > 0))
    default property alias control: slot.data
    signal reset()
    // The page keeps which rows are open: its rows are rebuilt after each change.
    signal toggleDetails()

    component Heading: Text {
        color: Theme.textFaint
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
    }
    component Body: Text {
        color: Theme.textSoft
        font.pixelSize: 13
        wrapMode: Text.WordWrap
        lineHeight: 1.2
        Layout.fillWidth: true
    }

    implicitHeight: outer.implicitHeight + 30
    radius: 12
    color: hover.hovered ? "#18181c" : "transparent"
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    HoverHandler { id: hover }

    ColumnLayout {
        id: outer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 12

    RowLayout {
        id: layout
        Layout.fillWidth: true
        spacing: 24

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5
            RowLayout {
                spacing: 8
                Text {
                    text: row.title
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Rectangle {
                    visible: row.showOverride && row.overridden
                    radius: 6
                    color: Theme.accentSoft
                    border.color: Theme.accentLine
                    implicitWidth: own.implicitWidth + 16
                    implicitHeight: 22
                    Text {
                        id: own
                        anchors.centerIn: parent
                        text: qsTr("Own to this game")
                        color: Theme.accentText
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
                Rectangle {
                    visible: row.showOverride && !row.overridden
                    radius: 6
                    color: "#1b1b20"
                    implicitWidth: global.implicitWidth + 16
                    implicitHeight: 22
                    Text {
                        id: global
                        anchors.centerIn: parent
                        text: qsTr("As global")
                        color: Theme.textFaint
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                }
            }
            Text {
                visible: text !== ""
                text: row.description
                color: Theme.textFaint
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                lineHeight: 1.15
            }
            Item {
                visible: row.hasMore
                implicitWidth: moreRow.implicitWidth
                implicitHeight: moreRow.implicitHeight + 2
                Row {
                    id: moreRow
                    spacing: 4
                    Text {
                        text: row.expanded ? qsTr("Hide details") : qsTr("Details")
                        color: moreArea.containsMouse ? Theme.accentHover : Theme.accentText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        d: Theme.icons.chevron
                        color: Theme.accentText
                        size: 13
                        rotation: row.expanded ? 180 : 0
                        Behavior on rotation { NumberAnimation { duration: Theme.fast } }
                    }
                }
                MouseArea {
                    id: moreArea
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: row.toggleDetails()
                }
            }
            Row {
                spacing: 6
                visible: row.gain !== "" || row.cost !== ""
                topPadding: 2
                Rectangle {
                    visible: row.gain !== ""
                    radius: 6
                    color: "#16233a"
                    width: gainText.implicitWidth + 14
                    height: 22
                    Text {
                        id: gainText
                        anchors.centerIn: parent
                        text: "+ " + row.gain
                        color: "#93c5fd"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
                Rectangle {
                    visible: row.cost !== ""
                    radius: 6
                    color: "#2e2410"
                    width: costText.implicitWidth + 14
                    height: 22
                    Text {
                        id: costText
                        anchors.centerIn: parent
                        text: "− " + row.cost
                        color: "#fcd34d"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
        Item {
            id: slot
            enabled: !row.locked
            opacity: row.locked ? 0.5 : 1
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: childrenRect.width
            implicitHeight: childrenRect.height
        }
        Rectangle {
            visible: row.showOverride && row.overridden
            enabled: !row.locked
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: 34
            implicitHeight: 34
            radius: 10
            color: back.containsMouse ? "#25252c" : "transparent"
            Icon {
                anchors.centerIn: parent
                d: Theme.icons.undo
                color: Theme.textMuted
                size: 16
            }
            MouseArea {
                id: back
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: row.reset()
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: row.expanded
        visible: active
        sourceComponent: Rectangle {
            readonly property var g: row.guide || ({})
            radius: 10
            color: "#141418"
            border.color: Theme.line
            implicitHeight: panel.implicitHeight + 28

            ColumnLayout {
                id: panel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 14
                spacing: 12

                ColumnLayout {
                    visible: (g.what || "") !== ""
                    spacing: 4
                    Layout.fillWidth: true
                    Heading { text: qsTr("What it does") }
                    Body { text: g.what || "" }
                }
                ColumnLayout {
                    visible: (g.effect || "") !== ""
                    spacing: 4
                    Layout.fillWidth: true
                    Heading { text: qsTr("In game") }
                    Body { text: g.effect || "" }
                }
                ColumnLayout {
                    visible: (g.what || "") === "" && row.details !== ""
                    spacing: 4
                    Layout.fillWidth: true
                    Body { text: row.details }
                }
                Flow {
                    visible: (g.chips || []).length > 0
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: g.chips || []
                        Rectangle {
                            required property var modelData
                            radius: 6
                            color: modelData.kind === "plus" ? "#16233a"
                                 : modelData.kind === "minus" ? "#2e2410" : "#1d1d23"
                            width: chipText.implicitWidth + 14
                            height: 22
                            Text {
                                id: chipText
                                anchors.centerIn: parent
                                text: modelData.text
                                color: modelData.kind === "plus" ? "#93c5fd"
                                     : modelData.kind === "minus" ? Theme.warn : Theme.textMuted
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: (g.choices || []).length > 0
                    spacing: 6
                    Layout.fillWidth: true
                    Heading { text: qsTr("The choices") }
                    Repeater {
                        model: g.choices || []
                        Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: 8
                            color: modelData.current ? Theme.accentSoft : "transparent"
                            border.color: modelData.current ? Theme.accentLine : Theme.line
                            implicitHeight: choiceColumn.implicitHeight + 16
                            ColumnLayout {
                                id: choiceColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 3
                                RowLayout {
                                    spacing: 8
                                    Text {
                                        text: modelData.label
                                        color: modelData.current ? Theme.accentText : Theme.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }
                                    Text {
                                        visible: modelData.current
                                        text: qsTr("current")
                                        color: Theme.accentText
                                        font.pixelSize: 11
                                    }
                                }
                                Body {
                                    text: modelData.text
                                    font.pixelSize: 12
                                    color: Theme.textMuted
                                }
                            }
                        }
                    }
                }
                Text {
                    visible: (g.reco || "") !== ""
                    text: g.reco || ""
                    color: Theme.accentText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }
    }
}
