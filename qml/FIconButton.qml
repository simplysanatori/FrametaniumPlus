import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Icon-only button with a short tooltip.
ToolButton {
    id: control
    property string iconName
    property string tip
    property color iconColor: Material.foreground
    implicitWidth: Math.round(48 * Math.max(1, Theme.scale * 0.9))
    implicitHeight: implicitWidth
    contentItem: Icon { name: control.iconName; color: control.enabled ? control.iconColor : Material.hintTextColor }
    Keys.onReturnPressed: if (enabled) clicked()
    Keys.onEnterPressed: if (enabled) clicked()
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600
    Accessible.name: tip
    FocusRing { radiusHint: control.width / 2 - 5 }
}
