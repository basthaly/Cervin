// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A picture that fills the item, cropped: `position` is the part kept when it is too tall (0 its
// top, 100 its bottom; Image itself only knows top, middle and bottom).
Item {
    id: root
    property url source
    property real position: 50
    property int maxWidth: 2560
    readonly property bool ready: image.status === Image.Ready
    clip: true

    Image {
        id: image
        readonly property real fit: implicitWidth > 0 && implicitHeight > 0
                                    ? Math.max(root.width / implicitWidth, root.height / implicitHeight) : 0
        source: root.source
        sourceSize.width: root.maxWidth
        asynchronous: true
        smooth: true
        mipmap: true
        width: implicitWidth * fit
        height: implicitHeight * fit
        x: (root.width - width) / 2
        y: (root.height - height) * root.position / 100
    }
}
