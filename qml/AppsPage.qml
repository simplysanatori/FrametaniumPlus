import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: page
    objectName: "appsPage"
    signal openApp(string appId)
    property string selectedId
    property bool restoring: false

    function focusDefault() {
        if (list.count > 0) { list.forceActiveFocus(); restoreSelection() }
        else filterField.forceActiveFocus()
    }
    function restoreSelection() {
        const i = appsModel.indexOf(selectedId)
        list.currentIndex = i >= 0 ? i : Math.min(Math.max(list.currentIndex, 0), list.count - 1)
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
    }
    function openMenuFor(index) {
        const id = appsModel.idAt(index)
        if (!id) return
        list.currentIndex = index
        rowMenu.appId = id
        rowMenu.appName = list.currentItem ? list.currentItem.name : id
        rowMenu.hasUpdate = list.currentItem ? list.currentItem.hasUpdate : false
        rowMenu.installed = list.currentItem ? list.currentItem.installed : false
        rowMenu.pinned = list.currentItem ? list.currentItem.pinned : false
        rowMenu.kind = list.currentItem ? list.currentItem.kind : ""
        if (list.currentItem) rowMenu.popup(list.currentItem, list.currentItem.width - rowMenu.width - 16, list.currentItem.height / 2)
        else rowMenu.popup()
    }

    Connections {
        target: appsModel
        function onModelAboutToBeReset() { page.restoring = true }
        function onModelReset() { Qt.callLater(() => { page.restoreSelection(); page.restoring = false }) }
    }
    Timer { interval: 30000; running: true; repeat: true; onTriggered: appsModel.refreshTimes() }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pageMargin
        anchors.rightMargin: Theme.pageMargin
        anchors.topMargin: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                spacing: 0
                Layout.fillWidth: true
                Label { text: qsTr("Apps"); font.pixelSize: Theme.headline; font.bold: true }
                Label {
                    text: jobs.checking ? qsTr("Checking for updates") : qsTr("Last checked %1").arg(appsModel.lastChecked)
                    color: Material.hintTextColor
                    font.pixelSize: Theme.small
                }
            }
            FButton {
                id: checkButton
                text: qsTr("Check for updates")
                flat: true
                enabled: !jobs.checking
                tip: qsTr("Select on the pad")
                onClicked: jobs.checkAll()
            }
            FButton {
                id: updateAllButton
                text: appsModel.updateCount > 0 ? qsTr("Update All (%1)").arg(appsModel.updateCount) : qsTr("Update All")
                highlighted: true
                enabled: appsModel.updateCount > 0 && !jobs.updatingAll
                tip: qsTr("Start on the pad")
                onClicked: jobs.updateAll()
            }
            FIconButton {
                id: sortButton
                iconName: "sort"
                tip: qsTr("Sort")
                onClicked: sortMenu.popup(sortButton, sortButton.width - sortMenu.width, sortButton.height)
                FMenu {
                    id: sortMenu
                    width: 280
                    Repeater {
                        model: [
                            { key: "name", text: qsTr("Name") },
                            { key: "author", text: qsTr("Author") },
                            { key: "updates", text: qsTr("Updates first") },
                            { key: "date", text: qsTr("Latest release") }
                        ]
                        MenuItem {
                            required property var modelData
                            text: modelData.text
                            checkable: true
                            checked: appsModel.sortKey === modelData.key
                            onTriggered: { appsModel.sortKey = modelData.key; ui.setPref("apps/sort", modelData.key) }
                        }
                    }
                }
            }
        }

        Label {
            visible: ui.newerVersion !== ""
            text: qsTr("Frametanium Plus %1 is installed. Close and reopen it to use it.").arg(ui.newerVersion)
            color: Material.accent
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        PercentBar {
            Layout.fillWidth: true
            visible: jobs.checking || jobs.updatingAll
            percent: jobs.updatingAll ? jobs.updateAllPercent : jobs.checkPercent
            step: jobs.updatingAll ? qsTr("Updating") : qsTr("Checking for updates")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            FTextField {
                id: filterField
                objectName: "filterField"
                Layout.fillWidth: true
                placeholderText: qsTr("Filter")
                text: appsModel.filterText
                onTextChanged: appsModel.filterText = text
                Keys.onReturnPressed: if (list.count > 0) page.focusDefault()
            }
            FButton {
                text: qsTr("Updates only")
                checkable: true
                checked: appsModel.updatesOnly
                flat: !checked
                highlighted: checked
                onToggled: appsModel.updatesOnly = checked
            }
        }

        ListView {
            id: list
            objectName: "appsList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: appsModel
            activeFocusOnTab: true
            keyNavigationEnabled: true
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onCurrentIndexChanged: if (!page.restoring && currentIndex >= 0) page.selectedId = appsModel.idAt(currentIndex)
            onActiveFocusChanged: if (activeFocus && currentIndex < 0 && count > 0) currentIndex = 0
            delegate: AppRow {
                width: ListView.view.width
                showFocus: ListView.isCurrentItem && list.activeFocus && ui.keyboardMode
                onOpen: { list.currentIndex = index; page.selectedId = appId; page.openApp(appId) }
                onMenu: page.openMenuFor(index)
                onUpdate: jobs.install(appId)
            }
            Keys.onReturnPressed: if (currentItem) currentItem.open()
            Keys.onEnterPressed: if (currentItem) currentItem.open()
            Keys.onSpacePressed: if (currentItem) currentItem.open()
            Keys.onMenuPressed: page.openMenuFor(currentIndex)
            Keys.onLeftPressed: (e) => { e.accepted = true }
            Keys.onRightPressed: (e) => { e.accepted = true }

            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                width: parent.width * 0.7
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Material.hintTextColor
                text: appsModel.totalCount === 0 ? qsTr("No apps yet. Add one from Discover or Add App.") : qsTr("Nothing matches the filter.")
            }
        }
    }

    FMenu {
        id: rowMenu
        property string appId
        property string appName
        property bool hasUpdate
        property bool installed
        property bool pinned
        property string kind
        width: 300
        MenuItem { text: qsTr("Open"); onTriggered: page.openApp(rowMenu.appId) }
        MenuItem {
            text: rowMenu.hasUpdate ? qsTr("Update") : rowMenu.installed ? qsTr("Reinstall") : qsTr("Install")
            enabled: rowMenu.kind !== "track"
            onTriggered: jobs.install(rowMenu.appId)
        }
        MenuItem { text: qsTr("Check for updates"); onTriggered: jobs.check(rowMenu.appId) }
        MenuItem { text: rowMenu.pinned ? qsTr("Unpin") : qsTr("Pin to top"); onTriggered: appsModel.togglePin(rowMenu.appId) }
        MenuItem { text: qsTr("Mark as updated"); enabled: rowMenu.hasUpdate; onTriggered: appsModel.markUpdated(rowMenu.appId) }
        MenuSeparator {}
        MenuItem { text: rowMenu.installed ? qsTr("Uninstall") : qsTr("Remove"); onTriggered: removeSheet.ask(rowMenu.appId, rowMenu.appName) }
    }
    RemoveSheet { id: removeSheet }

    Component.onCompleted: appsModel.sortKey = ui.pref("apps/sort", "name")
}
