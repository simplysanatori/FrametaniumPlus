import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Progress bar with the % next to it (always), and an optional step line.
ColumnLayout {
    id: bar
    property int percent: 0
    property string step
    spacing: 2
    Label {
        visible: bar.step !== ""
        text: bar.step
        font.pixelSize: Theme.small
        color: Material.hintTextColor
        elide: Text.ElideRight
        Layout.fillWidth: true
    }
    RowLayout {
        spacing: 10
        Layout.fillWidth: true
        ProgressBar {
            Layout.fillWidth: true
            from: 0; to: 100
            value: bar.percent
        }
        Label {
            text: bar.percent + "%"
            font.pixelSize: Theme.small
            font.bold: true
            Layout.preferredWidth: Math.round(44 * Theme.scale)
            horizontalAlignment: Text.AlignRight
        }
    }
}
