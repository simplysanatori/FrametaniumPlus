import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One row of the Apps list. The list owns focus; this row shows the highlight when it's current.
ItemDelegate {
    id: row
    required property int index
    required property string appId
    required property string name
    required property string author
    required property string letter
    required property string iconUrl
    required property bool installed
    required property string installedVersion
    required property string latestVersion
    required property bool hasUpdate
    required property bool devBuild
    required property string error
    required property bool pinned
    required property var categories
    required property bool busy
    required property int percent
    required property string step
    required property bool trackOnly
    required property string kind
    property bool showFocus: false
    signal open()
    signal menu()
    signal update()

    focusPolicy: Qt.NoFocus
    height: implicitHeight
    padding: 12
    leftPadding: 16
    rightPadding: 16
    font.pixelSize: Theme.body
    highlighted: showFocus
    onClicked: open()
    onPressAndHold: menu()

    TapHandler { acceptedButtons: Qt.RightButton; onTapped: row.menu() }

    background: Rectangle {
        radius: 12
        color: row.showFocus ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.14)
                             : row.hovered ? Qt.rgba(Material.foreground.r, Material.foreground.g, Material.foreground.b, 0.05) : "transparent"
        border.width: row.showFocus ? Theme.focusWidth : 0
        border.color: Material.accent
    }

    contentItem: RowLayout {
        spacing: 16
        LetterAvatar { letter: row.letter; name: row.name; source: row.iconUrl; Layout.alignment: Qt.AlignVCenter }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            RowLayout {
                spacing: 8
                Layout.fillWidth: true
                Label { text: row.name; font.pixelSize: Theme.title; font.bold: true; elide: Text.ElideRight; Layout.maximumWidth: row.width * 0.45 }
                Icon { visible: row.pinned; name: "pin"; color: Material.hintTextColor; implicitWidth: Theme.small; implicitHeight: Theme.small }
                Label { text: row.author; color: Material.hintTextColor; font.pixelSize: Theme.small; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: children.length > 0
                Chip { visible: row.hasUpdate && !row.busy; text: qsTr("Update"); filled: true; clickable: true; onClicked: row.update() }
                Chip { visible: row.devBuild; text: qsTr("Dev build"); tint: Material.theme === Material.Dark ? Material.color(Material.Amber) : "#8A5A00" }
                Chip { visible: row.error !== ""; text: qsTr("Error"); tint: Material.color(Material.Red, Material.Shade300) }
                Chip { visible: row.trackOnly; text: qsTr("Track only"); tint: Material.hintTextColor }
                Repeater {
                    model: row.categories
                    Chip { required property string modelData; text: modelData; tint: (Material.theme === Material.Dark ? "#EFB8C8" : "#7D5260") }
                }
            }
            PercentBar {
                visible: row.busy
                Layout.fillWidth: true
                percent: row.percent
                step: row.step
            }
        }
        Label {
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            horizontalAlignment: Text.AlignRight
            font.pixelSize: Theme.body
            color: row.hasUpdate ? Material.accent : (row.installed ? Material.foreground : Material.hintTextColor)
            text: !row.installed ? (row.trackOnly && row.latestVersion ? qsTr("Latest %1").arg(row.latestVersion) : qsTr("Not installed"))
                  : row.hasUpdate ? row.installedVersion + "  →  " + row.latestVersion
                  : row.installedVersion
            elide: Text.ElideLeft
            Layout.maximumWidth: row.width * 0.32
        }
    }
}
