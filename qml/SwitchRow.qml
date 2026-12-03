import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Label + switch. The whole row toggles (A, Enter, Space or a click).
ItemDelegate {
    id: row
    property string label
    property string tip
    property bool isOn
    signal switched(bool on)
    Layout.fillWidth: true
    focusPolicy: Qt.StrongFocus
    implicitHeight: Theme.rowHeight
    font.pixelSize: Theme.body
    contentItem: RowLayout {
        spacing: 16
        Label { text: row.label; Layout.fillWidth: true; elide: Text.ElideRight; color: row.enabled ? Material.foreground : Material.hintTextColor }
        Switch {
            checkable: false
            checked: row.isOn
            enabled: row.enabled
            focusPolicy: Qt.NoFocus
            onClicked: row.switched(!row.isOn)
        }
    }
    onClicked: switched(!isOn)
    Keys.onReturnPressed: if (enabled) switched(!isOn)
    Keys.onEnterPressed: if (enabled) switched(!isOn)
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600
    FocusRing { radiusHint: 4; anchors.margins: -2 }
}
