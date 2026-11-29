// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// A drop-down list in the Cervin look.
ComboBox {
    id: combo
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
        width: combo.width - 8
        height: 38
        contentItem: Text {
            text: item.modelData
            color: item.index === combo.currentIndex ? Theme.accentText : Theme.text
            font.pixelSize: 14
            verticalAlignment: Text.AlignVCenter
            leftPadding: 10
        }
        background: Rectangle {
            radius: 8
            color: item.hovered ? "#25252c" : "transparent"
        }
    }
    popup: Popup {
        y: combo.height + 6
        width: combo.width
        padding: 4
        implicitHeight: contentItem.implicitHeight + 8
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
        }
        background: Rectangle {
            radius: 12
            color: "#1b1b20"
            border.color: Theme.lineStrong
        }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    }
}
