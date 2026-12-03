import QtQuick
import QtQuick.Controls.Material

// The big focus highlight for keyboard and pad use. Hidden while the pointer (laser/mouse) is in use.
Rectangle {
    property Item target: parent
    property bool show: target && target.activeFocus && ui.keyboardMode
    property real radiusHint: 10
    anchors.fill: target
    anchors.margins: -5
    radius: radiusHint + 5
    color: "transparent"
    border.width: Theme.focusWidth
    border.color: Material.accent
    visible: show
    z: 100
}
