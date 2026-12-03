import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Light/dark switch, top right on every page.
FIconButton {
    readonly property bool dark: Material.theme === Material.Dark
    iconName: dark ? "sun" : "moon"
    tip: dark ? qsTr("Light mode") : qsTr("Dark mode")
    onClicked: appSettings.theme = dark ? "light" : "dark"
}
