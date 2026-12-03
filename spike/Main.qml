import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    visible: true; width: 1280; height: 720; title: "Frametanium Plus spike"
    Material.theme: Material.Dark; Material.accent: Material.Teal
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 12
        Label { text: "Frametanium Plus spike"; font.pixelSize: 28 }
        RowLayout {
            TextField { id: url; Layout.fillWidth: true; placeholderText: "GitHub URL"; focus: true
                onTextChanged: spikeLog.add("typed: " + text) }
            Button { text: "Paste"; onClicked: { url.paste(); spikeLog.add("paste -> " + url.text) } }
            Button { text: "Steam keyboard"; onClicked: spikeLog.openUrl("steam://open/keyboard") }
        }
        Label { text: "Press pad buttons, click with the laser, type in the field."; opacity: 0.7 }
        Pane { Layout.fillWidth: true; Layout.fillHeight: true
            Label { anchors.fill: parent; text: spikeLog.text; font.family: "monospace"; font.pixelSize: 16; wrapMode: Text.WrapAnywhere } }
    }
}
