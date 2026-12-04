import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

ScrollPage {
    id: page
    objectName: "importExportPage"
    function focusDefault() { exportPath.forceActiveFocus() }

    ImportExport { id: io }
    property var others: io.managers()
    function found(key) { for (const m of others) if (m.key === key) return m; return null }

    Label { text: qsTr("Import/Export"); font.pixelSize: Theme.headline; font.bold: true }

    SectionHeader { text: qsTr("Export") }
    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        FTextField { id: exportPath; Layout.fillWidth: true; text: io.defaultExportPath; placeholderText: qsTr("File path") }
        FButton { text: qsTr("Export"); highlighted: true; enabled: exportPath.text.trim() !== ""; onClicked: io.exportTo(exportPath.text) }
    }

    SectionHeader { text: qsTr("Import") }
    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        FTextField { id: importPath; Layout.fillWidth: true; text: io.defaultExportPath; placeholderText: qsTr("File path") }
        FButton { text: qsTr("Import"); enabled: importPath.text.trim() !== ""; onClicked: io.importFrom(importPath.text) }
    }
    FButton {
        Layout.topMargin: 8
        text: qsTr("Import from frame-updates")
        tip: qsTr("The Frame Updates app list")
        enabled: io.frameUpdatesFound
        onClicked: io.importFrameUpdates()
    }
    FButton {
        text: qsTr("Import from Frametanium")
        tip: page.found("frametanium") ? qsTr("New apps: %1").arg(page.found("frametanium").apps) : qsTr("Nothing new in Frametanium")
        enabled: !!page.found("frametanium")
        onClicked: { io.importManager("frametanium"); page.others = io.managers() }
    }
    FButton {
        text: qsTr("Import from Obtainium")
        // The export found in Downloads or Documents, else the file in the Import field.
        tip: page.found("obtainium") ? page.found("obtainium").file : qsTr("Its export file: enter it in the Import field")
        enabled: !!page.found("obtainium") || importPath.text.trim() !== ""
        onClicked: {
            if (page.found("obtainium")) io.importManager("obtainium")
            else io.importFrom(importPath.text)
            page.others = io.managers()
        }
    }

    Label {
        visible: io.report !== ""
        Layout.fillWidth: true
        Layout.topMargin: 16
        text: io.report
        wrapMode: Text.Wrap
        color: io.reportOk ? Material.foreground : Material.color(Material.Red, Material.Shade300)
    }
}
