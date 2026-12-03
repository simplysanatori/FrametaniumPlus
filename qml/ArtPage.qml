import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: page
    objectName: "artPage"
    property string appId
    function focusDefault() { bar.backButton.forceActiveFocus() }
    StackView.onActivated: Qt.callLater(focusDefault)
    ColumnLayout {
        anchors.fill: parent
        AppBar { id: bar; title: qsTr("Pick art"); onBackClicked: page.StackView.view.pop() }
        Item { Layout.fillHeight: true }
    }
}
