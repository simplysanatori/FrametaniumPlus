import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: window
    visible: true
    width: 1280
    height: 720
    title: "Frametanium Plus"

    // Obtainium's colours: seed #6438B5; dark uses the lighter tonal purple Material 3 makes from it.
    Material.theme: appSettings.theme === "dark" ? Material.Dark : appSettings.theme === "system" ? Material.System : Material.Light
    Material.accent: Material.theme === Material.Dark ? "#CFBCFF" : "#6438B5"
    Material.primary: Material.theme === Material.Dark ? "#CFBCFF" : "#6438B5"
    color: Material.theme === Material.Dark ? "#1C1B1F" : "#F6F1FD"
    font.pixelSize: Theme.body

    onActiveFocusItemChanged: {
        if (!activeFocusItem) return
        ui.ensureVisible(activeFocusItem)
        // Focus fell back to a container (e.g. the button it came from got disabled): give it to the page.
        // Also when it landed on a hidden page (a menu closing after a tab switch put it back there).
        if (lostFocus()) Qt.callLater(focusCurrentPage)
    }
    function lostFocus() {
        const f = activeFocusItem
        return !f || f === stack || f === rootScope || !f.visible
    }
    function focusCurrentPage() {
        if (ui.popupOpen || !lostFocus()) return
        if (stack.depth > 1) stack.currentItem.focusDefault(); else home.focusPage()
    }

    function openApp(id) {
        if (!id) return
        if (stack.depth > 1) stack.pop(null)
        stack.push(appPageComponent, { appId: id })
    }
    function back() {
        const p = ui.topPopup()
        if (p) { p.close(); return }
        if (stack.depth > 1) { stack.pop(); return }
        if (home.currentTab !== 0) home.setTab(0)
    }
    function padAction(name) {
        ui.keyboardMode = true
        if (name === "back") { back(); return }
        if (ui.popupOpen) return
        switch (name) {
        case "search": if (stack.depth > 1) stack.pop(null); home.search(); break
        case "prevTab": if (stack.depth === 1) home.setTab(home.currentTab - 1); break
        case "nextTab": if (stack.depth === 1) home.setTab(home.currentTab + 1); break
        case "updateAll": jobs.updateAll(); break
        case "check": jobs.checkAll(); break
        }
    }

    FocusScope {
        id: rootScope
        anchors.fill: parent
        focus: true
        // Arrows that nothing else used move along the focus chain; Esc goes back.
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) { window.back(); e.accepted = true; return }
            const back = e.key === Qt.Key_Up || e.key === Qt.Key_Left
            const fwd = e.key === Qt.Key_Down || e.key === Qt.Key_Right
            if ((back || fwd) && ui.moveFocus(window.activeFocusItem, fwd, null)) e.accepted = true
        }
        StackView {
            id: stack
            anchors.fill: parent
            focus: true
            initialItem: Home { id: home; onOpenApp: (id) => window.openApp(id) }
        }
    }

    Component {
        id: appPageComponent
        AppPage { onOpenArt: (id) => stack.push(artPageComponent, { appId: id }) }
    }
    Component {
        id: artPageComponent
        ArtPage {}
    }

    // Desktop keys for the pad's shortcut buttons.
    Shortcut { sequence: "Ctrl+F"; enabled: !ui.popupOpen; onActivated: window.padAction("search") }
    Shortcut { sequences: ["Ctrl+PgUp", "Ctrl+Shift+Tab"]; enabled: !ui.popupOpen; onActivated: window.padAction("prevTab") }
    Shortcut { sequences: ["Ctrl+PgDown", "Ctrl+Tab"]; enabled: !ui.popupOpen; onActivated: window.padAction("nextTab") }
    Shortcut { sequence: "Ctrl+U"; enabled: !ui.popupOpen; onActivated: window.padAction("updateAll") }
    Shortcut { sequences: ["F5", "Ctrl+R"]; enabled: !ui.popupOpen; onActivated: window.padAction("check") }

    Connections {
        target: gamepad
        function onAction(name) { window.padAction(name) }
    }
    Connections {
        target: jobs
        function onMessage(text, error) { snackbar.show(text, error) }
    }
    Connections {
        target: appSettings
        function onMessage(text, error) { snackbar.show(text, error) }
    }

    ConfirmSheets {}
    ImportOfferSheet { id: importOffer; onClosed: { if (importOffer.imported) jobs.checkAll(); Qt.callLater(home.focusPage) } }
    Snackbar { id: snackbar; bottomOffset: stack.depth === 1 ? 90 : 0 }

    Component.onCompleted: {
        if (appSettings.checkOnStart) jobs.checkAll()
        Qt.callLater(home.focusPage)
        Qt.callLater(importOffer.offer)
    }
}
