import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 520
    height: 860
    minimumWidth: 460
    minimumHeight: 840
    // Hidden when started at login; the launcher brings it forward.
    visible: !startHidden
    title: "Hush"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool quitConfirmed: false

    // Steps to the next installed engine.
    function cycleEngine() {
        const list = backend.engines
        const at = list.findIndex(e => e.id === backend.engine)
        for (let i = 1; i < list.length; ++i) {
            const next = list[(at + i) % list.length]
            if (next.installed) { backend.engine = next.id; return }
        }
    }

    // Closing the window keeps Hush working in the background when asked to.
    // Otherwise quitting removes the Hush Microphone from every app using it,
    // so ask first.
    onClosing: (close) => {
        close.accepted = false
        if (quitConfirmed || !backend.active)
            backend.quit()
        else if (backend.keepRunning)
            win.hide()
        else
            quitDialog.open()
    }

    // Meters keep the microphone open, so they only run while visible.
    Binding { target: backend; property: "metering"; value: win.visible }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    // Q quits for good, even with background mode on.
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: backend.active ? quitDialog.open() : backend.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.toggle() }
    Shortcut { sequence: "D"; context: Qt.ApplicationShortcut; onActivated: backend.toggleDefault() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: backend.toggleListening() }
    Shortcut { sequence: "H"; context: Qt.ApplicationShortcut; onActivated: backend.highpass = !backend.highpass }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: { backend.refreshMicrophones(); backend.refreshEngines() } }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; onActivated: win.cycleEngine() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; onActivated: micBox.popup.open() }
    Shortcut { sequences: ["Down", "["]; context: Qt.ApplicationShortcut; onActivated: backend.boost -= 1 }
    Shortcut { sequences: ["Up", "]"]; context: Qt.ApplicationShortcut; onActivated: backend.boost += 1 }
    Shortcut { sequences: ["Left", "-"]; context: Qt.ApplicationShortcut; onActivated: backend.strength -= 5 }
    Shortcut { sequences: ["Right", "+", "="]; context: Qt.ApplicationShortcut; onActivated: backend.strength += 5 }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14

            // Header: name, and the one switch that matters.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    spacing: 2
                    Label { text: "Hush"; font.pixelSize: 26; font.weight: Font.DemiBold }
                    Label {
                        text: backend.active ? qsTr("Noise removal is on") : qsTr("Noise removal is off")
                        color: backend.active ? theme.accent : "#8a8a90"
                        font.pixelSize: 14
                    }
                }
                Item { Layout.fillWidth: true }
                Switch {
                    id: power
                    checked: backend.active
                    onToggled: backend.setActive(checked)
                    scale: 1.3
                    Accessible.name: qsTr("Noise removal")
                }
            }

            // Error banner. Problems are shown, never quietly worked around.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.error.length > 0
                implicitHeight: errorText.implicitHeight + 20
                radius: Math.min(4, theme.radius)
                color: "#3a1517"
                border.color: "#a33"
                Label {
                    id: errorText
                    anchors.fill: parent
                    anchors.margins: 10
                    anchors.rightMargin: 34
                    text: backend.error
                    wrapMode: Text.Wrap
                    color: "#ffb4b4"
                }
                ToolButton {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    text: "✕"
                    onClicked: backend.clearError()
                }
            }

            Label { text: qsTr("Microphone"); color: "#8a8a90"; font.pixelSize: 13 }
            ComboBox {
                id: micBox
                Layout.fillWidth: true
                Layout.topMargin: -10
                model: backend.microphones
                textRole: "description"
                valueRole: "name"
                currentIndex: indexOfValue(backend.microphone)
                onActivated: backend.microphone = currentValue
                displayText: count > 0 ? currentText : qsTr("No microphone found")
            }

            Label { text: qsTr("Engine"); color: "#8a8a90"; font.pixelSize: 13 }
            RowLayout {
                id: engineRow
                Layout.fillWidth: true
                Layout.topMargin: -10
                spacing: 10
                // Both cards as tall as the taller one's text, and no taller.
                readonly property real cardHeight: {
                    let h = 0
                    for (let i = 0; i < engineCards.count; ++i) {
                        const card = engineCards.itemAt(i)
                        if (card) h = Math.max(h, card.implicitHeight)
                    }
                    return h
                }
                Repeater {
                    id: engineCards
                    model: backend.engines
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        readonly property bool chosen: backend.engine === modelData.id
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: engineRow.cardHeight
                        Layout.minimumHeight: engineRow.cardHeight
                        implicitHeight: cardText.implicitHeight + 24
                        radius: Math.min(6, theme.radius)
                        color: chosen ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                        border.width: chosen ? 2 : 1
                        border.color: chosen ? theme.accent : "#2c2c30"
                        opacity: modelData.installed ? 1 : 0.55
                        ColumnLayout {
                            id: cardText
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 3
                            Label { text: card.modelData.name; font.pixelSize: 15; font.weight: Font.DemiBold; color: card.chosen ? theme.accent : "white" }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                font.pixelSize: 12
                                color: "#8a8a90"
                                text: card.modelData.installed ? card.modelData.detail
                                      : qsTr("Not installed. Run: omarchy-pkg-add %1").arg(card.modelData.package)
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: card.modelData.installed
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: backend.engine = card.modelData.id
                        }
                    }
                }
            }

            // Strength, as NVIDIA Broadcast calls it.
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("Strength"); color: "#8a8a90"; font.pixelSize: 13 }
                Item { Layout.fillWidth: true }
                Label {
                    text: qsTr("%1%").arg(backend.strength.toLocaleString(Qt.locale(), 'f', 0))
                    font.pixelSize: 13
                    color: theme.accent
                    // Re-render when the language changes.
                    property string lang: translator.language
                }
            }
            Slider {
                Layout.fillWidth: true
                Layout.topMargin: -14
                from: 0; to: 100; stepSize: 1
                value: backend.strength
                onMoved: backend.strength = value
            }

            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("Mic boost"); color: "#8a8a90"; font.pixelSize: 13 }
                Item { Layout.fillWidth: true }
                Label {
                    text: qsTr("+%1 dB").arg(backend.boost.toLocaleString(Qt.locale(), 'f', 0))
                    font.pixelSize: 13
                    color: theme.accent
                    property string lang: translator.language
                }
            }
            Slider {
                Layout.fillWidth: true
                Layout.topMargin: -14
                from: 0; to: 24; stepSize: 1
                value: backend.boost
                onMoved: backend.boost = value
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: -10
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Label { text: qsTr("Cut low rumble"); font.pixelSize: 15 }
                    Label {
                        text: qsTr("Filters out fans, traffic, and desk bumps below 80 Hz")
                        color: "#8a8a90"; font.pixelSize: 12
                        wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                }
                Switch { checked: backend.highpass; onToggled: backend.highpass = checked }
            }

            // Before and after.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                MicMeter { Layout.fillWidth: true; label: qsTr("Your microphone"); level: backend.inputMeter.level; active: backend.active; accent: "#8a8a90" }
                MicMeter { Layout.fillWidth: true; label: backend.virtualName; level: backend.outputMeter.level; active: backend.active; accent: theme.accent }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Button {
                    Layout.fillWidth: true
                    enabled: backend.active
                    highlighted: backend.isDefault
                    Material.foreground: backend.isDefault ? theme.accentForeground : undefined
                    text: backend.isDefault ? qsTr("Default microphone ✓") : qsTr("Make default microphone")
                    onClicked: backend.toggleDefault()
                }
                Button {
                    Layout.fillWidth: true
                    enabled: backend.active
                    checkable: true
                    checked: backend.listening
                    text: backend.listening ? qsTr("Stop listening") : qsTr("Listen to myself")
                    onClicked: backend.toggleListening()
                }
            }

            // Background and login.
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222226" }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: -6
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Label { text: qsTr("Keep running when closed"); font.pixelSize: 15 }
                    Label {
                        text: qsTr("Closing the window leaves noise removal on. Open Hush again from the launcher.")
                        color: "#8a8a90"; font.pixelSize: 12
                        wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                }
                Switch { checked: backend.keepRunning; onToggled: backend.keepRunning = checked }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: -10
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Label { text: qsTr("Start at login"); font.pixelSize: 15 }
                    Label {
                        text: qsTr("Starts in the background with noise removal on.")
                        color: "#8a8a90"; font.pixelSize: 12
                        wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                }
                Switch { checked: backend.startAtLogin; onToggled: backend.startAtLogin = checked }
            }

            Item { Layout.fillHeight: true }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: "#6a6a70"
                font.pixelSize: 12
                text: backend.active
                      ? qsTr("Pick “%1” as the microphone in Discord, OBS, or your browser, or press D to make it the default.").arg(backend.virtualName)
                      : qsTr("Press Space to start. Nothing changes for your other apps until you pick the Hush Microphone.")
            }
            Label {
                text: qsTr("Press ? for shortcuts")
                color: "#4a4a50"; font.pixelSize: 12
            }
        }

        // Shortcut overlay.
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#f70e0e10"
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }
            GridLayout {
                anchors.centerIn: parent
                columns: 2
                columnSpacing: 24
                rowSpacing: 10
                Repeater {
                    model: [
                        ["Space", qsTr("Turn noise removal on or off")],
                        ["← →", qsTr("Lower or raise strength")],
                        ["↓ ↑", qsTr("Lower or raise mic boost")],
                        ["M", qsTr("Choose the microphone")],
                        ["E", qsTr("Switch engine")],
                        ["H", qsTr("Cut low rumble on or off")],
                        ["D", qsTr("Make Hush the default microphone, or undo")],
                        ["L", qsTr("Listen to yourself")],
                        ["R", qsTr("Look for microphones and engines again")],
                        ["?", qsTr("Show or hide shortcuts")],
                        ["Q", qsTr("Quit Hush completely")]
                    ]
                    delegate: RowLayout {
                        Layout.columnSpan: 2
                        spacing: 16
                        Rectangle {
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 28
                            radius: Math.min(4, theme.radius)
                            color: "#222226"
                            Label { anchors.centerIn: parent; text: modelData[0]; color: theme.accent; font.family: "monospace" }
                        }
                        Label { text: modelData[1] }
                    }
                }
            }
        }
    }

    Dialog {
        id: quitDialog
        anchors.centerIn: parent
        modal: true
        title: qsTr("Quit Hush?")
        Label {
            width: 300
            wrapMode: Text.Wrap
            text: qsTr("The Hush Microphone goes away when Hush quits, so apps using it will switch back to your raw microphone.")
        }
        footer: DialogButtonBox {
            Button { text: qsTr("Cancel"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
            Button { text: qsTr("Quit"); highlighted: true; DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole }
        }
        onAccepted: { win.quitConfirmed = true; backend.quit() }
    }
}
