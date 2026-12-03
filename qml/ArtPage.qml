import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

// Pick Steam art from SteamGridDB, one kind per tab. Applied live.
Item {
    id: page
    objectName: "artPage"
    property string appId
    function focusDefault() { tabs.itemAt(tabs.currentIndex).forceActiveFocus() }
    StackView.onActivated: Qt.callLater(focusDefault)

    readonly property var kinds: [
        { kind: "portrait", text: qsTr("Portrait"), w: 150, h: 225 },
        { kind: "wide", text: qsTr("Wide"), w: 276, h: 129 },
        { kind: "hero", text: qsTr("Hero"), w: 300, h: 97 },
        { kind: "logo", text: qsTr("Logo"), w: 250, h: 100 },
        { kind: "icon", text: qsTr("Icon"), w: 120, h: 120 }
    ]
    readonly property var current: kinds[tabs.currentIndex]

    ArtModel { id: art; appId: page.appId; kind: page.current.kind }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        AppBar { id: bar; title: qsTr("Pick art"); onBackClicked: page.StackView.view.pop() }
        TabBar {
            id: tabs
            Layout.fillWidth: true
            Layout.leftMargin: Theme.pageMargin
            Layout.rightMargin: Theme.pageMargin
            background: Item {}
            Repeater {
                model: page.kinds
                TabButton {
                    required property var modelData
                    required property int index
                    text: modelData.text
                    font.pixelSize: Theme.body
                    focusPolicy: Qt.StrongFocus
                    // Moving focus onto a tab selects it.
                    onActiveFocusChanged: if (activeFocus) tabs.currentIndex = index
                    Keys.onReturnPressed: tabs.currentIndex = index
                    Keys.onDownPressed: (e) => { if (grid.count > 0) grid.forceActiveFocus(); else e.accepted = false }
                    FocusRing { radiusHint: 6; anchors.margins: -2 }
                }
            }
        }
        Label {
            Layout.leftMargin: Theme.pageMargin
            visible: art.loading || art.error !== "" || (art.candidates.length === 0 && !art.loading)
            text: art.loading ? qsTr("Searching SteamGridDB") : art.error !== "" ? art.error : qsTr("Nothing found")
            color: art.error !== "" ? Material.color(Material.Red, Material.Shade300) : Material.hintTextColor
        }
        GridView {
            id: grid
            objectName: "artGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Theme.pageMargin
            Layout.rightMargin: Theme.pageMargin
            clip: true
            model: art.candidates
            activeFocusOnTab: true
            keyNavigationEnabled: true
            highlightMoveDuration: 0
            cellWidth: page.current.w + 24
            cellHeight: page.current.h + 48
            readonly property int columns: Math.max(1, Math.floor(width / cellWidth))
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onActiveFocusChanged: if (activeFocus && currentIndex < 0 && count > 0) currentIndex = 0
            Keys.onUpPressed: (e) => { if (currentIndex < columns) page.focusDefault(); else moveCurrentIndexUp() }
            Keys.onLeftPressed: (e) => { if (currentIndex % columns === 0) e.accepted = false; else moveCurrentIndexLeft() }
            Keys.onReturnPressed: art.apply(currentIndex)
            Keys.onEnterPressed: art.apply(currentIndex)
            Keys.onSpacePressed: art.apply(currentIndex)
            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                readonly property bool isCurrent: GridView.isCurrentItem && grid.activeFocus && ui.keyboardMode
                readonly property bool applied: art.appliedId === modelData.id
                width: grid.cellWidth
                height: grid.cellHeight
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 10
                    color: cell.isCurrent ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.14) : "transparent"
                    border.width: cell.isCurrent ? Theme.focusWidth : (cell.applied ? 2 : 0)
                    border.color: Material.accent
                }
                Image {
                    id: thumb
                    x: 12; y: 10
                    width: page.current.w
                    height: page.current.h
                    source: cell.modelData.thumb
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                }
                Rectangle {
                    visible: cell.applied
                    anchors.right: thumb.right
                    anchors.top: thumb.top
                    anchors.margins: 6
                    width: Theme.icon + 8; height: width
                    radius: width / 2
                    color: Material.accent
                    Icon { anchors.centerIn: parent; width: Theme.icon; height: Theme.icon; name: "check"; color: Material.theme === Material.Dark ? "#381E72" : "white" }
                }
                Label {
                    anchors.top: thumb.bottom
                    anchors.topMargin: 4
                    x: 12
                    width: page.current.w
                    text: cell.modelData.author
                    font.pixelSize: Theme.small
                    color: Material.hintTextColor
                    elide: Text.ElideRight
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { grid.currentIndex = cell.index; art.apply(cell.index) }
                }
            }
        }
    }
}
