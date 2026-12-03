import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// App icon, or the first letter on a colour taken from the name.
Rectangle {
    id: avatar
    property string letter
    property string name
    property string source
    implicitWidth: Math.round(52 * Math.max(1, Theme.scale * 0.9))
    implicitHeight: implicitWidth
    radius: width * 0.28
    color: source !== "" ? "transparent" : hashColor(name)
    function hashColor(s) {
        let h = 0
        for (let i = 0; i < s.length; ++i) h = (h * 31 + s.charCodeAt(i)) % 360
        return Qt.hsla(h / 360, 0.45, Material.theme === Material.Dark ? 0.42 : 0.55, 1)
    }
    Label {
        anchors.centerIn: parent
        visible: avatar.source === ""
        text: avatar.letter
        color: "white"
        font.pixelSize: avatar.height * 0.48
        font.bold: true
    }
    Image {
        anchors.fill: parent
        visible: avatar.source !== ""
        source: avatar.source
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        sourceSize.width: 128
        sourceSize.height: 128
    }
}
