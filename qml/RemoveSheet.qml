import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// "Uninstall X?" with exactly what goes: its uninstaller, its files, its Steam entry, and (when asked) its data.
// Stop tracking leaves everything installed. Apps Plus can't uninstall safely only get Stop tracking.
Sheet {
    id: sheet
    property string appId
    property string appName
    property var plan: ({})
    readonly property bool canUninstall: plan.blocked === ""
    readonly property var dataPaths: plan.dataPaths || []
    signal removed()
    title: canUninstall ? qsTr("Uninstall %1?").arg(appName) : qsTr("Remove %1?").arg(appName)
    initialFocus: cancelButton
    function ask(id, name) {
        appId = id; appName = name
        plan = jobs.uninstallPlan(id)
        deleteData.isOn = false
        open()
    }
    function lines(list) { return (list || []).join("\n") }

    Label {
        visible: !sheet.canUninstall
        text: qsTr("Can't uninstall it here: %1.").arg(sheet.plan.blocked || "")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Label { visible: sheet.canUninstall && !!sheet.plan.script; text: qsTr("Runs its uninstaller"); color: Material.hintTextColor }
    Label {
        visible: sheet.canUninstall && !!sheet.plan.script
        text: sheet.plan.script || ""
        font.family: "monospace"; font.pixelSize: Theme.small
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
    }
    Label { visible: sheet.canUninstall && (sheet.plan.files || []).length > 0; text: qsTr("Deletes"); color: Material.hintTextColor }
    Label {
        visible: sheet.canUninstall && (sheet.plan.files || []).length > 0
        text: sheet.lines(sheet.plan.files)
        font.family: "monospace"; font.pixelSize: Theme.small
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
    }
    Label { visible: sheet.canUninstall && !!sheet.plan.steamEntry; text: qsTr("Removes its Steam entry") }
    SwitchRow {
        id: deleteData
        visible: sheet.canUninstall && sheet.dataPaths.length > 0
        label: qsTr("Also delete the app's data")
        tip: qsTr("Saves, settings and downloads it keeps there")
        onSwitched: (on) => isOn = on
    }
    Label {
        visible: deleteData.visible && deleteData.isOn
        text: sheet.lines(sheet.dataPaths)
        font.family: "monospace"; font.pixelSize: Theme.small
        color: Material.color(Material.Red, Material.Shade300)
        wrapMode: Text.WrapAnywhere
        Layout.fillWidth: true
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        Layout.topMargin: 8
        spacing: 12
        FButton { id: cancelButton; text: qsTr("Cancel"); flat: true; onClicked: sheet.close() }
        FButton {
            text: qsTr("Stop tracking")
            tip: qsTr("Leaves it installed")
            flat: sheet.canUninstall
            highlighted: !sheet.canUninstall
            onClicked: { jobs.remove(sheet.appId, false); sheet.answer(); sheet.removed() }
        }
        FButton {
            visible: sheet.canUninstall
            text: qsTr("Uninstall")
            highlighted: true
            Material.accent: Material.Red
            onClicked: { jobs.remove(sheet.appId, true, deleteData.visible && deleteData.isOn); sheet.answer() }
        }
    }
}
