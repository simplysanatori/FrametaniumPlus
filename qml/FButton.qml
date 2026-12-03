import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Material 3 button: filled (highlighted), tonal (default) or text (flat). Takes Enter/Return, shows the focus ring.
// Drawn without layer effects so it looks the same on every renderer.
Button {
    id: control
    property string tip
    readonly property bool dark: Material.theme === Material.Dark
    font.pixelSize: Theme.body
    function activate() {
        if (!enabled) return
        if (checkable) { toggle(); toggled() }
        clicked()
    }
    Keys.onReturnPressed: activate()
    Keys.onEnterPressed: activate()
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600

    contentItem: Label {
        text: control.text
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        color: !control.enabled ? Material.hintTextColor
             : control.highlighted ? (control.dark ? "#381E72" : "white")
             : control.Material.accent
    }
    background: Rectangle {
        implicitWidth: 64
        implicitHeight: Math.max(40, Math.round(44 * Theme.scale))
        radius: height / 2
        color: {
            const a = control.Material.accent
            if (!control.enabled) return control.flat ? "transparent" : Qt.rgba(0.5, 0.5, 0.5, 0.15)
            if (control.highlighted) return control.down ? Qt.darker(a, 1.15) : control.hovered ? Qt.lighter(a, 1.08) : a
            const base = control.flat ? 0 : 0.14
            return Qt.rgba(a.r, a.g, a.b, base + (control.down ? 0.16 : control.hovered ? 0.08 : 0))
        }
    }
    FocusRing { radiusHint: control.background.height / 2 }
}
