import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Modal sheet. Arrows move between its controls, B/Esc/click outside close it; `dismissed` fires when it closed
// without an answer (so a waiting job is never left hanging).
Dialog {
    id: sheet
    default property alias body: column.data
    property Item returnFocus
    property Item initialFocus
    property bool answered: false
    signal dismissed()
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 96 : 720, 760)
    modal: true
    popupType: Popup.Item
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    font.pixelSize: Theme.body
    padding: 16
    topPadding: 4

    function answer() { answered = true; close() }

    // Own background and header: no layer effects (same look on every renderer). M3 surface colours.
    background: Rectangle {
        radius: 28
        color: sheet.Material.theme === Material.Dark ? "#2B2930" : "#F3EDF7"
    }
    header: Label {
        text: sheet.title
        visible: text !== ""
        font.pixelSize: Theme.title
        wrapMode: Text.Wrap
        leftPadding: 24; rightPadding: 24; topPadding: 24; bottomPadding: 8
    }

    contentItem: FocusScope {
        id: scope
        implicitWidth: column.implicitWidth
        implicitHeight: Math.min(column.implicitHeight + 16, (sheet.parent ? sheet.parent.height : 720) - 180)
        Flickable {
            id: flick
            anchors.fill: parent
            contentHeight: column.implicitHeight + 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ColumnLayout {
                id: column
                x: 8; y: 8
                width: flick.width - 16
                spacing: 12
            }
        }
        Keys.onPressed: (e) => {
            const back = e.key === Qt.Key_Up || e.key === Qt.Key_Left
            const fwd = e.key === Qt.Key_Down || e.key === Qt.Key_Right
            if ((back || fwd) && ui.moveFocus(ui.focusItem(), fwd, scope)) e.accepted = true
        }
    }
    onAboutToShow: {
        answered = false
        // Opened from a menu item: go back to what the menu came from, not the closing menu.
        const f = ui.focusItem()
        returnFocus = ui.inPopup(f) && !ui.isInside(f, scope) ? ui.menuReturn() : f
        ui.popupOpened(sheet)
    }
    onOpened: {
        if (initialFocus) initialFocus.forceActiveFocus()
        else ui.moveFocus(scope, true, scope)
    }
    onAboutToHide: ui.popupClosed(sheet)
    onClosed: {
        if (!answered) dismissed()
        if (returnFocus && returnFocus.visible) returnFocus.forceActiveFocus()
    }
}
