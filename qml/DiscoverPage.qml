import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

Item {
    id: page
    objectName: "discoverPage"
    signal openApp(string appId)
    signal searchGithub(string text)
    property string selectedUrl
    property bool restoring: false
    function focusDefault() { (list.count > 0 ? list : filterField).forceActiveFocus() }
    function focusFilter() { filterField.forceActiveFocus(); filterField.selectAll() }
    function restoreSelection() {
        const i = discover.indexOf(selectedUrl)
        list.currentIndex = i >= 0 ? i : list.count > 0 ? 0 : -1
        if (i >= 0) list.positionViewAtIndex(i, ListView.Contain)
        else list.positionViewAtBeginning()
    }
    function addRow(i, install) {
        const id = discover.add(i, install)
        if (id && install) page.openApp(id)
    }
    function openMenuFor(i) {
        if (i < 0 || !list.itemAtIndex(i)) return
        list.currentIndex = i
        const it = list.itemAtIndex(i)
        rowMenu.row = i
        rowMenu.entry = { name: it.name, url: it.url, appId: it.appId, added: it.added, installable: it.installable,
                          linkChecked: it.linkChecked, resolving: it.resolving, hidden: it.hidden }
        rowMenu.popup(it, it.width - rowMenu.width - 16, it.height / 2)
    }

    DiscoverModel { id: discover }
    Connections {
        target: discover
        function onModelAboutToBeReset() { page.restoring = true }
        function onModelReset() { Qt.callLater(() => { page.restoreSelection(); page.restoring = false }) }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pageMargin
        anchors.rightMargin: Theme.pageMargin
        anchors.topMargin: 16
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: 56   // room for the light/dark switch
            spacing: 12
            Label { text: qsTr("Discover"); font.pixelSize: Theme.headline; font.bold: true; Layout.fillWidth: true }
            FButton {
                visible: discover.hiddenCount > 0
                text: qsTr("Show hidden (%1)").arg(discover.hiddenCount)
                checkable: true
                checked: discover.showHidden
                flat: !checked
                highlighted: checked
                onToggled: discover.showHidden = checked
            }
            FButton { id: refreshButton; text: qsTr("Refresh"); flat: true; enabled: !discover.loading; onClicked: discover.refresh(true) }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            FTextField {
                id: filterField
                objectName: "discoverFilter"
                Layout.fillWidth: true
                placeholderText: qsTr("Search Discover")
                text: discover.filterText
                onTextChanged: discover.filterText = text
                Keys.onReturnPressed: if (list.count > 0) page.focusDefault()
                Keys.onEnterPressed: if (list.count > 0) page.focusDefault()
            }
            FButton {
                id: categoryButton
                objectName: "categoryButton"
                text: discover.category === "" ? qsTr("All categories") : discover.category
                flat: discover.category === ""
                highlighted: discover.category !== ""
                onClicked: categoryMenu.popup(categoryButton, categoryButton.width - categoryMenu.width, categoryButton.height)
                FMenu {
                    id: categoryMenu
                    width: 320
                    Instantiator {
                        model: [""].concat(discover.categories)
                        delegate: MenuItem {
                            required property string modelData
                            text: modelData === "" ? qsTr("All categories") : modelData
                            checkable: true
                            checked: discover.category === modelData
                            font.pixelSize: Theme.body
                            onTriggered: discover.category = modelData
                        }
                        onObjectAdded: (index, object) => categoryMenu.insertItem(index, object)
                        onObjectRemoved: (index, object) => categoryMenu.removeItem(object)
                    }
                }
            }
        }
        Label { visible: discover.loading; text: qsTr("Loading the list"); color: Material.hintTextColor }
        Label { visible: discover.error !== ""; text: discover.error; color: Material.color(Material.Red, Material.Shade300); wrapMode: Text.Wrap; Layout.fillWidth: true }

        ListView {
            id: list
            objectName: "discoverList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: discover
            activeFocusOnTab: true
            keyNavigationEnabled: true
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onCurrentIndexChanged: if (!page.restoring && currentIndex >= 0) page.selectedUrl = discover.urlAt(currentIndex)
            onActiveFocusChanged: if (activeFocus && currentIndex < 0 && count > 0) currentIndex = 0

            ColumnLayout {
                anchors.centerIn: parent
                visible: list.count === 0 && !discover.loading
                spacing: 12
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Nothing matches.")
                    color: Material.hintTextColor
                }
                FButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: discover.filterText.trim() !== ""
                    text: qsTr("Search GitHub")
                    onClicked: page.searchGithub(discover.filterText.trim())
                }
            }
            section.property: "section"
            section.delegate: Label {
                required property string section
                text: section
                width: ListView.view.width
                topPadding: 16
                bottomPadding: 4
                leftPadding: 16
                font.pixelSize: Theme.small
                font.bold: true
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 1
                color: Material.accent
            }
            delegate: ItemDelegate {
                id: row
                required property int index
                required property string name
                required property string author
                required property string description
                required property bool installable
                required property bool linkChecked
                required property bool added
                required property bool isNew
                required property bool hidden
                required property string url
                required property string appId
                required property bool resolving
                required property int stars
                readonly property bool showFocus: ListView.isCurrentItem && list.activeFocus && ui.keyboardMode
                width: ListView.view.width
                focusPolicy: Qt.NoFocus
                padding: 12
                leftPadding: 16
                rightPadding: 16
                opacity: hidden ? 0.55 : 1
                onClicked: { list.currentIndex = index; page.openMenuFor(index) }
                background: Rectangle {
                    radius: 12
                    color: row.showFocus ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.14)
                                         : row.hovered ? Qt.rgba(Material.foreground.r, Material.foreground.g, Material.foreground.b, 0.05) : "transparent"
                    border.width: row.showFocus ? Theme.focusWidth : 0
                    border.color: Material.accent
                }
                contentItem: RowLayout {
                    spacing: 16
                    LetterAvatar { letter: row.name.charAt(0).toUpperCase(); name: row.name }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        RowLayout {
                            spacing: 8
                            Label { text: row.name; font.pixelSize: Theme.title; font.bold: true }
                            Label { text: row.author; color: Material.hintTextColor; font.pixelSize: Theme.small; elide: Text.ElideRight; Layout.fillWidth: true }
                        }
                        Label {
                            visible: row.description !== ""
                            text: row.description
                            color: Material.hintTextColor
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Chip { visible: row.isNew; text: qsTr("New"); tip: qsTr("New in Discover since you last looked"); filled: true }
                            Chip {
                                visible: row.linkChecked
                                text: row.installable ? qsTr("Installable") : qsTr("No Frame download")
                                tip: row.installable ? qsTr("Has a download for the Frame") : qsTr("Install on its page lets you pick a file")
                                tint: row.installable ? Material.accent : Material.hintTextColor
                            }
                            Chip { visible: row.stars > 0; text: "★ " + row.stars; tip: qsTr("Stars on GitHub"); tint: Material.hintTextColor }
                            Chip { visible: row.added; text: qsTr("Added"); tip: qsTr("Already in your apps"); tint: Material.theme === Material.Dark ? "#EFB8C8" : "#7D5260" }
                            Chip { visible: row.hidden; text: qsTr("Hidden"); tip: qsTr("You hid it from Discover"); tint: Material.hintTextColor }
                        }
                    }
                    // Pointer shortcuts; the pad uses A / X for the same menu.
                    FButton {
                        visible: !row.added && (row.installable || !row.linkChecked)
                        enabled: !row.resolving
                        focusPolicy: Qt.NoFocus
                        text: qsTr("Add and install")
                        highlighted: true
                        onClicked: page.addRow(row.index, true)
                    }
                    FButton {
                        visible: !row.added
                        enabled: !row.resolving
                        focusPolicy: Qt.NoFocus
                        text: row.resolving ? qsTr("Looking it up") : qsTr("Add")
                        flat: true
                        onClicked: page.addRow(row.index, false)
                    }
                    FButton {
                        visible: row.added
                        focusPolicy: Qt.NoFocus
                        text: qsTr("Open")
                        flat: true
                        onClicked: page.openApp(discover.add(row.index, false))
                    }
                }
            }
            Keys.onReturnPressed: page.openMenuFor(currentIndex)
            Keys.onEnterPressed: page.openMenuFor(currentIndex)
            Keys.onSpacePressed: page.openMenuFor(currentIndex)
            Keys.onMenuPressed: page.openMenuFor(currentIndex)
            Keys.onLeftPressed: (e) => { e.accepted = true }
            Keys.onRightPressed: (e) => { e.accepted = true }
        }
    }

    FMenu {
        id: rowMenu
        property int row: -1
        property var entry: ({})
        width: 300
        MenuItem { visible: !!rowMenu.entry.added; height: visible ? implicitHeight : 0; enabled: visible; text: qsTr("Open"); onTriggered: page.openApp(discover.add(rowMenu.row, false)) }
        MenuItem { visible: !rowMenu.entry.added && (!!rowMenu.entry.installable || !rowMenu.entry.linkChecked); height: visible ? implicitHeight : 0; enabled: visible && !rowMenu.entry.resolving; text: qsTr("Add and install"); onTriggered: page.addRow(rowMenu.row, true) }
        MenuItem { visible: !rowMenu.entry.added; height: visible ? implicitHeight : 0; enabled: visible && !rowMenu.entry.resolving; text: qsTr("Add"); onTriggered: page.addRow(rowMenu.row, false) }
        MenuItem { text: qsTr("QR code"); onTriggered: qrSheet.show(rowMenu.entry.name, rowMenu.entry.url) }
        MenuItem { text: rowMenu.entry.hidden ? qsTr("Unhide") : qsTr("Hide"); onTriggered: discover.setHidden(rowMenu.row, !rowMenu.entry.hidden) }
    }

    Sheet {
        id: qrSheet
        property string url
        function show(name, u) { title = name; url = u; open() }
        initialFocus: qrClose
        RowLayout {
            spacing: 20
            QrItem { text: qrSheet.url; implicitWidth: 220; implicitHeight: 220 }
            ColumnLayout {
                Layout.fillWidth: true
                Label { text: qrSheet.url; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                Label { text: qsTr("Scan with your phone to open it."); color: Material.hintTextColor; font.pixelSize: Theme.small }
            }
        }
        FButton { id: qrClose; Layout.alignment: Qt.AlignRight; text: qsTr("Close"); flat: true; onClicked: qrSheet.close() }
    }
}
