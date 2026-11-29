// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Choices side by side; the violet thumb slides to the picked one.
Rectangle {
    id: seg
    property var options: []
    property int current: 0
    signal picked(int index)

    implicitWidth: row.implicitWidth + 8
    implicitHeight: 40
    width: implicitWidth
    height: implicitHeight
    radius: 12
    color: Theme.ground
    border.color: "#24242a"

    Rectangle {
        id: thumb
        readonly property Item target: repeater.count > seg.current ? repeater.itemAt(seg.current) : null
        y: 4
        height: seg.height - 8
        radius: 9
        color: "#2b2640"
        x: target ? target.x + 4 : 4
        width: target ? target.width : 0
        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }
    Row {
        id: row
        x: 4
        y: 4
        height: seg.height - 8
        Repeater {
            id: repeater
            model: seg.options
            delegate: Item {
                required property int index
                required property string modelData
                width: label.implicitWidth + 30
                height: row.height
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: modelData
                    font.pixelSize: 13
                    font.weight: index === seg.current ? Font.DemiBold : Font.Medium
                    color: index === seg.current ? "#ddd6fe" : hover.containsMouse ? Theme.text : Theme.textMuted
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        seg.current = index
                        seg.picked(index)
                    }
                }
            }
        }
    }
}
