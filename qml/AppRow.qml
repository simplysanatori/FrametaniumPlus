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
    required property string note
    property bool showFocus: false
    signal open()
    signal menu()
    signal update()

    function sentence(s) { return s === "" ? "" : s.charAt(0).toUpperCase() + s.slice(1) }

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

    // Every row is the same height (two fixed lines), so the icons sit on an even rhythm:
    // left, the name, then author + categories (or the progress bar while busy);
    // right, the version, then the status chips (or the current step while busy).
    readonly property int lineTwo: Theme.chipHeight

    contentItem: RowLayout {
        spacing: 16
        LetterAvatar { letter: row.letter; name: row.name; source: row.iconUrl; Layout.alignment: Qt.AlignVCenter }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 6
            // Plain positioning, not a layout: the name's width follows this line's width, and a layout
            // doing that rearranges forever on some Qt versions.
            Item {
                Layout.fillWidth: true
                implicitHeight: title.implicitHeight
                Label {
                    id: title
                    width: Math.min(implicitWidth, parent.width - (row.pinned ? Theme.small + 8 : 0))
                    text: row.name; font.pixelSize: Theme.title; font.bold: true; elide: Text.ElideRight; maximumLineCount: 1
                }
                Icon {
                    visible: row.pinned; name: "pin"; color: Material.hintTextColor
                    width: Theme.small; height: Theme.small
                    x: title.width + 8; anchors.verticalCenter: title.verticalCenter
                    HoverHandler { id: pinHover }
                    ToolTip.visible: pinHover.hovered
                    ToolTip.text: qsTr("Pinned to the top")
                    ToolTip.delay: 600
                }
            }
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: row.lineTwo
                // One line only: chips that don't fit wrap onto a second line that is clipped away, never half shown.
                Flow {
                    visible: !row.busy
                    anchors.fill: parent
                    clip: true
                    spacing: 8
                    Label {
                        text: row.author
                        color: Material.hintTextColor
                        font.pixelSize: Theme.small
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, parent.width * 0.5)
                        height: row.lineTwo
                        verticalAlignment: Text.AlignVCenter
                    }
                    Repeater {
                        model: row.categories
                        Chip { required property string modelData; text: modelData; tint: (Material.theme === Material.Dark ? "#EFB8C8" : "#7D5260") }
                    }
                }
                PercentBar {
                    visible: row.busy
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    percent: row.percent
                }
            }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            Layout.maximumWidth: row.width * 0.34
            spacing: 6
            Label {
                Layout.alignment: Qt.AlignRight
                Layout.maximumWidth: row.width * 0.34
                horizontalAlignment: Text.AlignRight
                font.pixelSize: Theme.body
                color: row.hasUpdate ? Material.accent : (row.installed ? Material.foreground : Material.hintTextColor)
                text: !row.installed ? (row.trackOnly && row.latestVersion ? qsTr("Latest %1").arg(row.latestVersion) : qsTr("Not installed"))
                      : row.hasUpdate ? row.installedVersion + "  →  " + row.latestVersion
                      : row.installedVersion
                elide: Text.ElideLeft
                maximumLineCount: 1
            }
            Item {
                Layout.alignment: Qt.AlignRight
                Layout.preferredHeight: row.lineTwo
                implicitWidth: row.busy ? stepLabel.implicitWidth : status.implicitWidth
                Row {
                    id: status
                    visible: !row.busy
                    anchors.right: parent.right
                    spacing: 6
                    Chip { visible: row.error !== ""; text: qsTr("Error"); tip: row.error; tint: Material.color(Material.Red, Material.Shade300) }
                    Chip { visible: row.devBuild; text: qsTr("Dev build"); tip: qsTr("A development build. Update All skips it."); tint: Material.theme === Material.Dark ? Material.color(Material.Amber) : "#8A5A00" }
                    Chip { visible: row.trackOnly; text: qsTr("Track only"); tip: row.note !== "" ? row.sentence(row.note) : qsTr("Shows new releases. Frametanium Plus doesn't install it."); tint: Material.hintTextColor }
                    Chip { visible: row.hasUpdate && !row.busy; text: qsTr("Update"); tip: qsTr("Update to %1").arg(row.latestVersion); filled: true; clickable: true; onClicked: row.update() }
                }
                Label {
                    id: stepLabel
                    visible: row.busy
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.step
                    font.pixelSize: Theme.small
                    color: Material.hintTextColor
                }
            }
        }
    }
}
