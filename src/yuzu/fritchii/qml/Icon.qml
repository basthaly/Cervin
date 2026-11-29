// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes

// A line icon from an SVG path drawn on a 24 x 24 grid.
Item {
    id: root
    property string d: ""
    property color color: Theme.textMuted
    property color fill: "transparent"
    property real size: 22
    property real stroke: 1.8
    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.fill.a > 0 ? "transparent" : root.color
            fillColor: root.fill
            strokeWidth: root.stroke
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.d }
        }
    }
}
