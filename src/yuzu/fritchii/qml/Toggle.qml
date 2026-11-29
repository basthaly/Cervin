// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// An on/off switch with a sliding knob.
Rectangle {
    id: toggle
    property bool checked: false
    signal toggled(bool on)

    implicitWidth: 48
    implicitHeight: 28
    width: implicitWidth
    height: implicitHeight
    radius: 14
    color: checked ? Theme.accent : "#2c2c33"
    Behavior on color { ColorAnimation { duration: 160 } }

    Rectangle {
        width: 22
        height: 22
        radius: 11
        y: 3
        x: toggle.checked ? toggle.width - width - 3 : 3
        color: toggle.checked ? Theme.accentInk : Theme.textFaint
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 160 } }
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            toggle.checked = !toggle.checked
            toggle.toggled(toggle.checked)
        }
    }
}
