// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A small form in the Cervin look (owner 2026-11-30): Create a room, Join by address, Moderation.
// `form` is the C++ side (FritchiiUi::QuickFormBridge); the classic widgets behind it stay the
// source of truth, so every value shown comes from form.state and every change goes back to it.
Rectangle {
    id: view
    color: "#111113" // the pages' own background (style.qss)

    readonly property int columns: width > 640 ? 2 : 1

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: page.implicitHeight + 8
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: page
            x: 4
            width: Math.min(flick.width - 8, 820)
            spacing: 18

            Text {
                Layout.fillWidth: true
                visible: form.intro !== ""
                text: form.intro
                color: Theme.textMuted
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                lineHeight: 1.2
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: grid.implicitHeight + 44
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.line

                GridLayout {
                    id: grid
                    x: 22
                    y: 22
                    width: parent.width - 44
                    columns: view.columns
                    columnSpacing: 22
                    rowSpacing: 18

                    Repeater {
                        model: form.fields
                        delegate: ColumnLayout {
                            id: field
                            required property var modelData
                            readonly property var st: form.state[modelData.id] || ({})
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            Layout.fillHeight: modelData.kind === "list"
                            Layout.columnSpan: modelData.wide ? view.columns : 1
                            Layout.preferredWidth: 1
                            spacing: 8
                            enabled: st.enabled !== false
                            opacity: enabled ? 1 : 0.5

                            Text {
                                visible: field.modelData.label !== ""
                                text: field.modelData.label
                                color: Theme.textSoft
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }

                            // Text and password.
                            TextField {
                                id: line
                                visible: field.modelData.kind === "text"
                                Layout.fillWidth: true
                                implicitHeight: 42
                                leftPadding: 14
                                rightPadding: 14
                                text: field.st.value !== undefined && field.modelData.kind === "text" ? field.st.value : ""
                                echoMode: field.modelData.password ? TextInput.Password : TextInput.Normal
                                maximumLength: field.modelData.maxLength > 0 ? field.modelData.maxLength : 32767
                                placeholderText: field.modelData.placeholder || ""
                                placeholderTextColor: Theme.textFaint
                                color: Theme.text
                                selectionColor: Theme.accentLine
                                font.pixelSize: 14
                                onTextEdited: form.setText(field.modelData.id, text)
                                background: Rectangle {
                                    radius: 10
                                    color: "#17171b"
                                    border.color: line.activeFocus ? Theme.accent : line.hovered ? "#3a3a42" : "#24242a"
                                    Behavior on border.color { ColorAnimation { duration: Theme.fast } }
                                }
                            }

                            // A drop-down list.
                            Combo {
                                visible: field.modelData.kind === "choice"
                                Layout.fillWidth: true
                                model: field.modelData.kind === "choice" ? (field.st.options || []) : []
                                currentIndex: field.modelData.kind === "choice" && field.st.value !== undefined ? field.st.value : -1
                                onActivated: (index) => form.setIndex(field.modelData.id, index)
                            }

                            // A number, with - and +.
                            Row {
                                visible: field.modelData.kind === "number"
                                spacing: 8
                                readonly property int number: field.modelData.kind === "number" && field.st.value !== undefined ? field.st.value : 0
                                GhostButton {
                                    text: "−"
                                    onClicked: form.setNumber(field.modelData.id, Math.max(field.modelData.min, parent.number - 1))
                                }
                                Rectangle {
                                    width: 64
                                    height: 40
                                    radius: 10
                                    color: "#17171b"
                                    border.color: "#24242a"
                                    Text {
                                        anchors.centerIn: parent
                                        text: parent.parent.number
                                        color: Theme.text
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                    }
                                }
                                GhostButton {
                                    text: "+"
                                    onClicked: form.setNumber(field.modelData.id, Math.min(field.modelData.max, parent.number + 1))
                                }
                            }

                            // Several lines.
                            Rectangle {
                                visible: field.modelData.kind === "multiline"
                                Layout.fillWidth: true
                                implicitHeight: 104
                                radius: 10
                                color: "#17171b"
                                border.color: area.activeFocus ? Theme.accent : "#24242a"
                                ScrollView {
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    TextArea {
                                        id: area
                                        text: field.modelData.kind === "multiline" && field.st.value !== undefined ? field.st.value : ""
                                        color: Theme.text
                                        selectionColor: Theme.accentLine
                                        font.pixelSize: 14
                                        wrapMode: TextEdit.Wrap
                                        leftPadding: 12
                                        rightPadding: 12
                                        topPadding: 10
                                        background: null
                                        onTextChanged: if (activeFocus) form.setText(field.modelData.id, text)
                                    }
                                }
                            }

                            // On or off.
                            Row {
                                visible: field.modelData.kind === "check"
                                spacing: 12
                                Toggle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    checked: field.modelData.kind === "check" && field.st.value === true
                                    onToggled: (on) => form.setChecked(field.modelData.id, on)
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: field.st.text || ""
                                    color: Theme.text
                                    font.pixelSize: 14
                                }
                            }

                            // A list to pick a row from.
                            Rectangle {
                                visible: field.modelData.kind === "list"
                                Layout.fillWidth: true
                                implicitHeight: 260
                                radius: 10
                                color: "#121215"
                                border.color: "#24242a"
                                readonly property var rows: field.modelData.kind === "list" ? (field.st.rows || []) : []
                                Text {
                                    anchors.centerIn: parent
                                    visible: parent.rows.length === 0
                                    text: field.modelData.hint
                                    color: Theme.textFaint
                                    font.pixelSize: 14
                                }
                                ListView {
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    clip: true
                                    spacing: 4
                                    model: parent.rows
                                    delegate: Rectangle {
                                        id: rowItem
                                        required property var modelData
                                        required property int index
                                        width: ListView.view.width
                                        height: 44
                                        radius: 8
                                        readonly property bool current: field.st.value === index
                                        color: current ? Theme.accentSoft : rowArea.containsMouse ? Theme.raised : "transparent"
                                        border.color: current ? Theme.accentLine : "transparent"
                                        Row {
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: 14
                                            spacing: 14
                                            Text {
                                                text: rowItem.modelData[0] || ""
                                                color: Theme.text
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: rowItem.modelData.slice(1).join("  ·  ")
                                                color: Theme.textMuted
                                                font.pixelSize: 13
                                            }
                                        }
                                        MouseArea {
                                            id: rowArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: form.select(field.modelData.id, rowItem.index)
                                        }
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: field.modelData.hint !== "" && field.modelData.kind !== "list"
                                text: field.modelData.hint
                                color: Theme.textFaint
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }

            // The buttons, right-aligned.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                Repeater {
                    model: form.actions
                    delegate: Loader {
                        id: action
                        required property var modelData
                        readonly property var st: form.state[modelData.id] || ({})
                        enabled: st.enabled !== false
                        opacity: enabled ? 1 : 0.5
                        sourceComponent: modelData.primary ? primaryAction : ghostAction
                        Component {
                            id: primaryAction
                            PrimaryButton {
                                text: action.st.text || ""
                                onClicked: form.press(action.modelData.id)
                            }
                        }
                        Component {
                            id: ghostAction
                            GhostButton {
                                text: action.st.text || ""
                                onClicked: form.press(action.modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
}
