import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Small rounded label: Update, Dev build, error, categories.
Rectangle {
    id: chip
    property string text
    property color tint: Material.accent
    property bool filled: false
    property bool clickable: false
    property string tip                    // shown on hover: what this chip means for this app
    signal clicked()
    implicitHeight: Theme.chipHeight      // one height everywhere, whatever the text
    implicitWidth: label.implicitWidth + 20
    radius: 8
    color: filled ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.16)
    border.width: filled ? 0 : 1
    border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.6)
    Label {
        id: label
        anchors.centerIn: parent
        text: chip.text
        font.pixelSize: Theme.small
        font.bold: chip.filled
        color: chip.filled ? (Material.theme === Material.Dark ? "#1b1b1f" : "white") : chip.tint
    }
    HoverHandler { id: hover; enabled: chip.tip !== "" }
    ToolTip {
        visible: hover.hovered && chip.tip !== ""
        text: chip.tip
        delay: 600
        width: Math.min(implicitWidth, Math.round(520 * Theme.scale))
    }
    MouseArea {
        anchors.fill: parent
        enabled: chip.clickable
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.clicked()
    }
}
