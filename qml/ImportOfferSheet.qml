import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

// First start with an empty list: other app managers here (Frame Updates, Frametanium, an Obtainium export)
// and how many apps each has. Asked once; Not now is remembered.
Sheet {
    id: sheet
    property var managers: []
    property bool imported: false
    readonly property bool one: managers.length === 1
    title: one ? qsTr("Found %1 with %2. Bring them over?").arg(managers[0].name).arg(count(managers[0].apps))
               : qsTr("Bring your apps over?")
    function count(n) { return n === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(n) }
    initialFocus: importButton
    onDismissed: ui.setPref("import/asked", true)   // B counts as Not now

    ImportExport { id: io }

    function offer() {
        if (ui.pref("import/asked", false) || appsModel.totalCount > 0) return
        managers = io.managers()
        if (managers.length > 0) open()
    }

    Repeater {
        model: sheet.one ? [] : sheet.managers
        Label { text: qsTr("%1: %2").arg(modelData.name).arg(sheet.count(modelData.apps)) }
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        Layout.topMargin: 8
        spacing: 12
        FButton {
            text: qsTr("Not now")
            flat: true
            onClicked: { ui.setPref("import/asked", true); sheet.answer() }
        }
        FButton {
            id: importButton
            text: qsTr("Import")
            highlighted: true
            onClicked: {
                ui.setPref("import/asked", true)
                let lines = []
                for (const m of sheet.managers) {
                    io.importManager(m.key)
                    lines.push(m.name + ": " + io.report.split("\n").join(", "))
                }
                jobs.message(lines.join("\n"), false)
                sheet.imported = true
                sheet.answer()
            }
        }
    }
}
