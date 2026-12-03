import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Label + current choice. Opens a menu of choices (no ComboBox: it would eat Up/Down).
// choices: [{value, text}]
ItemDelegate {
    id: row
    property string label
    property string tip
    property var choices: []
    property var value
    signal picked(var value)
    Layout.fillWidth: true
    focusPolicy: Qt.StrongFocus
    implicitHeight: Theme.rowHeight
    font.pixelSize: Theme.body

    function currentText() {
        for (let i = 0; i < choices.length; ++i) if (choices[i].value === value) return choices[i].text
        return ""
    }
    contentItem: RowLayout {
        spacing: 12
        Label { text: row.label; Layout.fillWidth: true; elide: Text.ElideRight }
        Label { text: row.currentText(); color: Material.accent; font.bold: true }
        Icon { name: "dropdown"; color: Material.accent; implicitWidth: Theme.icon; implicitHeight: Theme.icon }
    }
    onClicked: menu.popup(row, row.width - menu.width, row.height)
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600
    FocusRing { radiusHint: 4; anchors.margins: -2 }

    FMenu {
        id: menu
        width: Math.max(260, row.width * 0.4)
        Instantiator {
            model: row.choices
            delegate: MenuItem {
                required property var modelData
                text: modelData.text
                checkable: true
                checked: modelData.value === row.value
                font.pixelSize: Theme.body
                onTriggered: row.picked(modelData.value)
            }
            onObjectAdded: (index, object) => menu.insertItem(index, object)
            onObjectRemoved: (index, object) => menu.removeItem(object)
        }
        onAboutToShow: {
            for (let i = 0; i < row.choices.length; ++i) if (row.choices[i].value === row.value) currentIndex = i
        }
    }
}
