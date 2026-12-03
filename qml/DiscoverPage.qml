import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: page
    objectName: "discoverPage"
    signal openApp(string appId)
    function focusDefault() { placeholder.forceActiveFocus() }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        Label { text: qsTr("Discover"); font.pixelSize: Theme.headline; font.bold: true }
        FButton { id: placeholder; text: qsTr("Refresh"); flat: true }
        Item { Layout.fillHeight: true }
    }
}
