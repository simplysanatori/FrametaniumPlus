import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The five tabs and the bottom navigation bar.
Item {
    id: home
    objectName: "home"
    property int currentTab: 0
    signal openApp(string appId)
    readonly property var pages: [appsPage, discoverPage, addPage, importExportPage, settingsPage]

    function focusPage() { pages[currentTab].focusDefault() }
    function setTab(i) {
        currentTab = (i + pages.length) % pages.length
        Qt.callLater(focusPage)
    }
    function search() {
        if (currentTab === 1) { discoverPage.focusFilter(); return }
        setTab(2)
        Qt.callLater(() => addPage.focusUrl())
    }

    StackView.onActivated: Qt.callLater(focusPage)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        StackLayout {
            id: stackLayout
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: home.currentTab
            AppsPage { id: appsPage; onOpenApp: (id) => home.openApp(id) }
            DiscoverPage {
                id: discoverPage
                onOpenApp: (id) => home.openApp(id)
                onSearchGithub: (text) => { home.setTab(2); Qt.callLater(() => addPage.searchFor(text)) }
            }
            AddPage { id: addPage; onOpenApp: (id) => home.openApp(id) }
            ImportExportPage { id: importExportPage }
            SettingsPage { id: settingsPage }
        }
        NavBar {
            id: navBar
            Layout.fillWidth: true
            currentIndex: home.currentTab
            items: [
                { icon: "apps", text: qsTr("Apps"), badge: appsModel.updateCount },
                { icon: "discover", text: qsTr("Discover") },
                { icon: "addbox", text: qsTr("Add App") },
                { icon: "importexport", text: qsTr("Import/Export") },
                { icon: "settings", text: qsTr("Settings") }
            ]
            onSelected: (i) => { home.currentTab = i; Qt.callLater(home.focusPage) }
        }
    }
    ThemeToggle { anchors.top: parent.top; anchors.right: parent.right; anchors.topMargin: 8; anchors.rightMargin: 12; z: 10 }
}
