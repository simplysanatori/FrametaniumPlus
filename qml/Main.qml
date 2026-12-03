import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

ApplicationWindow {
    visible: true; width: 1280; height: 720; title: "Frametanium Plus"
    Material.theme: Material.Dark
    Label { anchors.centerIn: parent; text: updateAllMode ? "Update All" : "Frametanium Plus" }
}
