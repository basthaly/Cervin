// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The screen while a game starts (owner 2026-11-30). `loading` is the C++ side (LoadingScreen):
// the stage, the shaders done out of the total, the time left, the game's logo.
Rectangle {
    id: root
    color: "black"

    Connections {
        target: loading
        function onQuickFade() { fade.start() }
        function onQuickReset() {
            fade.stop()
            content.opacity = 1
        }
    }

    Item {
        id: content
        anchors.fill: parent

        NumberAnimation {
            id: fade
            target: content
            property: "opacity"
            to: 0
            duration: 450
            easing.type: Easing.OutCubic
        }

        Column {
            anchors.centerIn: parent
            spacing: 22
            width: Math.min(parent.width - 64, 520)

            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: loading.logo.length > 0
                source: loading.logo
                fillMode: Image.PreserveAspectFit
                width: Math.min(parent.width, 360)
                height: visible ? 150 : 0
                smooth: true
                mipmap: true
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: loading.stageText
                color: Theme.text
                font.pixelSize: 24
                font.weight: Font.Medium
            }

            // The shaders done (filled), or a band sliding while the length is unknown.
            Rectangle {
                id: track
                visible: loading.mode !== 0
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                height: 6
                radius: 3
                color: "#26262d"
                clip: true
                readonly property bool known: loading.mode === 1 && loading.total > 0

                Rectangle {
                    visible: track.known
                    height: parent.height
                    radius: 3
                    width: track.known ? parent.width * Math.min(1, loading.value / loading.total) : 0
                    color: Theme.accent
                    Behavior on width { NumberAnimation { duration: 200 } }
                }
                Rectangle {
                    id: band
                    visible: !track.known
                    height: parent.height
                    radius: 3
                    width: parent.width * 0.3
                    color: Theme.accent
                    SequentialAnimation on x {
                        running: band.visible
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: -band.width
                            to: track.width
                            duration: 1400
                            easing.type: Easing.InOutQuad
                        }
                    }
                }
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: loading.estimate.length > 0
                text: loading.estimate
                color: Theme.textFaint
                font.pixelSize: 14
            }
        }
    }
}
