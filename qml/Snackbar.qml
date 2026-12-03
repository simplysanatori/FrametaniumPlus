import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Short messages at the bottom ("AzaharVR 1.5.2 installed", errors). Not focusable.
Rectangle {
    id: snack
    property real bottomOffset: 0
    function show(text, error) {
        label.text = text
        isError = error
        visible = true
        timer.interval = error ? 7000 : 3500
        timer.restart()
    }
    property bool isError: false
    visible: false
    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: bottomOffset + 16
    width: Math.min(label.implicitWidth + 48, parent.width - 64)
    height: label.implicitHeight + 28
    radius: 10
    z: 1000
    color: isError ? Material.color(Material.Red, Material.Shade800) : (Material.theme === Material.Dark ? "#e6e1e5" : "#313033")
    Label {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, snack.parent.width - 112)
        wrapMode: Text.Wrap
        color: snack.isError ? "white" : (Material.theme === Material.Dark ? "#313033" : "#f4eff4")
        font.pixelSize: Theme.body
    }
    Timer { id: timer; onTriggered: snack.visible = false }
    MouseArea { anchors.fill: parent; onClicked: snack.visible = false }
}
