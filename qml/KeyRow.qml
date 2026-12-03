import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Write-only key field: the saved value never comes back, only "Saved".
RowLayout {
    id: row
    property string label
    property string tip
    property bool isSet
    signal save(string text)
    Layout.fillWidth: true
    spacing: 12
    Label { text: row.label; Layout.preferredWidth: 300 * Theme.scale; elide: Text.ElideRight }
    FTextField {
        id: field
        Layout.fillWidth: true
        echoMode: TextInput.Password
        placeholderText: row.isSet ? qsTr("Saved") : qsTr("Not set")
        onAccepted: saveButton.clicked()
        ToolTip.visible: row.tip !== "" && hovered
        ToolTip.text: row.tip
        ToolTip.delay: 600
    }
    FButton { id: saveButton; text: qsTr("Save"); enabled: field.text.trim() !== ""; onClicked: { row.save(field.text); field.text = "" } }
    FButton { text: qsTr("Clear"); flat: true; visible: row.isSet; onClicked: row.save("") }
}
