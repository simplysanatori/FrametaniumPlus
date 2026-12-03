import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Label + text field. `committed` fires on Enter or when focus leaves.
RowLayout {
    id: row
    property string label
    property string tip
    property alias text: field.text
    property alias placeholder: field.placeholderText
    property alias field: field
    signal committed(string text)
    Layout.fillWidth: true
    spacing: 16
    Label { text: row.label; Layout.preferredWidth: 300 * Theme.scale; elide: Text.ElideRight; font.pixelSize: Theme.body }
    FTextField {
        id: field
        Layout.fillWidth: true
        onAccepted: row.committed(text)
        onActiveFocusChanged: if (!activeFocus) row.committed(text)
        ToolTip.visible: row.tip !== "" && hovered
        ToolTip.text: row.tip
        ToolTip.delay: 600
    }
}
