// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// A drop-down list in the Cervin look. `descriptions` (optional, in the list's order): a line
// under each choice saying what it does (owner 2026-12-06).
ComboBox {
    id: combo
    property var descriptions: []
    readonly property bool described: descriptions.length > 0
    implicitWidth: 250
    implicitHeight: 40
    font.pixelSize: 14

    background: Rectangle {
        radius: 10
        color: Theme.ground
        border.color: combo.activeFocus || combo.popup.visible ? Theme.accent : combo.hovered ? "#3a3a42" : "#24242a"
        Behavior on border.color { ColorAnimation { duration: Theme.fast } }
    }
    contentItem: Text {
        leftPadding: 14
        rightPadding: 34
        text: combo.displayText
        color: Theme.text
        font: combo.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Icon {
        x: combo.width - width - 12
        anchors.verticalCenter: parent.verticalCenter
        d: Theme.icons.chevron
        color: Theme.textMuted
        size: 16
        rotation: combo.popup.visible ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: 160 } }
    }
    delegate: ItemDelegate {
        id: item
        required property int index
        required property string modelData
        readonly property string about: combo.described ? (combo.descriptions[item.index] || "") : ""
        width: combo.popup.width - 8
        height: item.about !== "" ? itemColumn.implicitHeight + 16 : 38
        contentItem: Column {
            id: itemColumn
            leftPadding: 10
            rightPadding: 10
            spacing: 2
            Text {
                width: itemColumn.width - 20
                height: item.about !== "" ? implicitHeight : 22
                text: item.modelData
                color: item.index === combo.currentIndex ? Theme.accentText : Theme.text
                font.pixelSize: 14
                font.weight: item.about !== "" ? Font.DemiBold : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            Text {
                visible: item.about !== ""
                width: itemColumn.width - 20
                text: item.about
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
        background: Rectangle {
            radius: 8
            color: item.hovered ? "#25252c" : "transparent"
        }
    }
    popup: Popup {
        y: combo.height + 6
        x: combo.described ? combo.width - width : 0
        width: combo.described ? Math.max(combo.width, 460) : combo.width
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, combo.described ? 560 : 100000)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
            currentIndex: combo.highlightedIndex
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        }
        background: Rectangle {
            radius: 12
            color: "#1b1b20"
            border.color: Theme.lineStrong
        }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    }
}
