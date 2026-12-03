import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// "Remove X?" Library apps and AppImages can also have their files deleted; installer apps are only untracked.
Sheet {
    id: sheet
    property string appId
    property string appName
    property string kind
    readonly property bool canDelete: kind === "library" || kind === "appimage"
    signal removed()
    title: qsTr("Remove %1?").arg(appName)
    initialFocus: cancelButton
    function ask(id, name, k) { appId = id; appName = name; kind = k; deleteFiles.isOn = false; open() }
    Label {
        visible: !sheet.canDelete
        text: qsTr("It stops being tracked here. The app stays installed.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    SwitchRow {
        id: deleteFiles
        visible: sheet.canDelete
        label: qsTr("Delete its files")
        onSwitched: (on) => isOn = on
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        Layout.topMargin: 8
        spacing: 12
        FButton { id: cancelButton; text: qsTr("Cancel"); flat: true; onClicked: sheet.close() }
        FButton {
            text: qsTr("Remove")
            highlighted: true
            Material.accent: Material.Red
            onClicked: {
                jobs.remove(sheet.appId, sheet.canDelete && deleteFiles.isOn)
                sheet.answer()
                sheet.removed()
            }
        }
    }
}
