import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: page
    objectName: "importExportPage"
    function focusDefault() { placeholder.forceActiveFocus() }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pageMargin
        Label { text: qsTr("Import/Export"); font.pixelSize: Theme.headline; font.bold: true }
        FButton { id: placeholder; text: qsTr("Export"); flat: true }
        Item { Layout.fillHeight: true }
    }
}
