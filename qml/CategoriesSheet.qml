import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Pick from the categories in use, or type new ones.
Sheet {
    id: sheet
    property var current: []
    property var picked: []
    signal save(var categories)
    title: qsTr("Categories")
    function edit() {
        picked = current.slice()
        newField.text = ""
        open()
    }
    function toggle(c) {
        const p = picked.slice()
        const i = p.indexOf(c)
        if (i >= 0) p.splice(i, 1); else p.push(c)
        picked = p
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: {
                const all = appsModel.allCategories()
                for (const c of sheet.picked) if (all.indexOf(c) < 0) all.push(c)
                return all
            }
            FButton {
                required property string modelData
                text: modelData
                checkable: true
                checked: sheet.picked.indexOf(modelData) >= 0
                highlighted: checked
                flat: !checked
                onToggled: sheet.toggle(modelData)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        FTextField {
            id: newField
            Layout.fillWidth: true
            placeholderText: qsTr("New category")
            onAccepted: addButton.clicked()
        }
        FButton {
            id: addButton
            text: qsTr("Add")
            flat: true
            enabled: newField.text.trim() !== ""
            onClicked: { const t = newField.text.trim(); if (sheet.picked.indexOf(t) < 0) sheet.toggle(t); newField.text = "" }
        }
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        Layout.topMargin: 8
        spacing: 12
        FButton { text: qsTr("Cancel"); flat: true; onClicked: sheet.close() }
        FButton { text: qsTr("Save"); highlighted: true; onClicked: { sheet.save(sheet.picked); sheet.answer() } }
    }
}
