// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// The control of one setting row (as QuickSettingsBridge builds them: kind, options, current,
// min, max, percent): a toggle, a segmented choice, a list, a slider or a number. Used by
// Settings and by a game's page (its own options). `picked` gives the new value.
// What the current choice does shows right under it, and each choice's text in the list
// (owner 2026-12-06: the details were far from what you change).
Column {
    id: control
    property var entry: ({})
    // The current choice's text under the control (off in a game page's compact list).
    property bool about: true
    signal picked(var value)
    spacing: 6

    Loader {
        id: loader
        x: control.width - width
        sourceComponent: entry.kind === "bool" ? toggleControl
                   : entry.kind === "enum"
                     ? (entry.options.length <= 3 && entry.options.join("").length < 34 ? segControl : comboControl)
                   : entry.kind === "range" ? rangeControl
                   : numberControl
    }
    Text {
        visible: text !== "" && control.about
        width: Math.max(loader.width, 300)
        text: control.entry.currentText || ""
        color: Theme.textMuted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        lineHeight: 1.15
    }

    Component {
        id: toggleControl
        Toggle {
            checked: control.entry.current
            onToggled: (on) => control.picked(on)
        }
    }
    Component {
        id: segControl
        Segmented {
            options: control.entry.options
            current: control.entry.current
            onPicked: (index) => control.picked(index)
        }
    }
    Component {
        id: comboControl
        Combo {
            implicitWidth: 300
            model: control.entry.options
            descriptions: control.entry.choiceTexts || []
            currentIndex: control.entry.current
            onActivated: (index) => control.picked(index)
        }
    }
    Component {
        id: rangeControl
        Row {
            spacing: 12
            Slider {
                id: slider
                width: 220
                anchors.verticalCenter: parent.verticalCenter
                from: control.entry.min
                to: control.entry.max
                stepSize: 1
                value: control.entry.current
                onPressedChanged: if (!pressed) control.picked(Math.round(value))
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Math.round(slider.value) + (control.entry.percent ? " %" : "")
                color: Theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
        }
    }
    Component {
        id: numberControl
        SpinBox {
            from: -999999
            to: 999999
            editable: true
            value: control.entry.current
            onValueModified: control.picked(value)
        }
    }
}
