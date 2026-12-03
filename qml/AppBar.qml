import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Top bar for pushed pages: back, title, actions.
RowLayout {
    id: bar
    property string title
    default property alias actions: actionRow.data
    property alias backButton: back
    signal backClicked()
    Layout.fillWidth: true
    Layout.leftMargin: 12
    Layout.rightMargin: 12
    Layout.topMargin: 8
    spacing: 8
    FIconButton { id: back; iconName: "back"; tip: qsTr("Back"); onClicked: bar.backClicked() }
    Label { text: bar.title; font.pixelSize: Theme.title; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
    RowLayout { id: actionRow; spacing: 4 }
    ThemeToggle {}
}
