import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One labelled level bar, segmented like a hardware meter.
ColumnLayout {
    id: meter
    property string label
    property real level: 0
    property bool active: false
    property color accent: "white"
    spacing: 6

    Label { text: meter.label; color: "#8a8a90"; font.pixelSize: 13 }

    Row {
        id: bar
        Layout.fillWidth: true
        height: 10
        spacing: 3
        readonly property int segments: 28
        Repeater {
            model: bar.segments
            Rectangle {
                width: (bar.width - bar.spacing * (bar.segments - 1)) / bar.segments
                height: bar.height
                radius: Math.min(2, theme.radius)
                readonly property bool lit: meter.active && index < Math.round(meter.level * bar.segments)
                color: lit ? (index >= bar.segments - 3 ? "#ff5b5b" : meter.accent) : "#222226"
                Behavior on color { ColorAnimation { duration: 60 } }
            }
        }
    }
}
