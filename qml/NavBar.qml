import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Material 3 navigation bar: icon in a pill when selected, label under it.
Rectangle {
    id: bar
    property int currentIndex: 0
    property var items: []          // [{icon, text, badge}]
    signal selected(int index)
    implicitHeight: Math.round(84 * Math.max(1, Theme.scale * 0.92))
    color: Material.theme === Material.Dark ? "#2B2930" : "#EBE3F7"

    function focusCurrent() { repeater.itemAt(currentIndex).forceActiveFocus() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        spacing: 8
        Repeater {
            id: repeater
            model: bar.items
            delegate: AbstractButton {
                id: tab
                required property var modelData
                required property int index
                readonly property bool current: index === bar.currentIndex
                Layout.fillWidth: true
                Layout.fillHeight: true
                focusPolicy: Qt.StrongFocus
                objectName: "nav-" + index
                onClicked: bar.selected(index)
                Keys.onReturnPressed: bar.selected(index)
                Keys.onEnterPressed: bar.selected(index)
                Accessible.name: modelData.text
                contentItem: Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 4
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: Math.round(64 * Math.max(1, Theme.scale * 0.9))
                            implicitHeight: Math.round(32 * Math.max(1, Theme.scale * 0.9))
                            radius: height / 2
                            color: tab.current ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.28) : "transparent"
                            Icon {
                                anchors.centerIn: parent
                                width: Theme.icon; height: Theme.icon
                                name: tab.modelData.icon
                                color: tab.current ? Material.foreground : Material.hintTextColor
                            }
                            Rectangle {
                                visible: (tab.modelData.badge || 0) > 0
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.rightMargin: 6
                                anchors.topMargin: -2
                                width: Math.max(height, badgeText.implicitWidth + 10)
                                height: badgeText.implicitHeight + 4
                                radius: height / 2
                                color: Material.color(Material.Red, Material.Shade400)
                                Label {
                                    id: badgeText
                                    anchors.centerIn: parent
                                    text: tab.modelData.badge || ""
                                    color: "white"
                                    font.pixelSize: Math.round(Theme.small * 0.85)
                                    font.bold: true
                                }
                            }
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: tab.modelData.text
                            font.pixelSize: Theme.small
                            font.bold: tab.current
                            color: tab.current ? Material.foreground : Material.hintTextColor
                        }
                    }
                }
                FocusRing { radiusHint: 12; anchors.margins: 2 }
            }
        }
    }
}
