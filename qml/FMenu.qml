import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Menu kept inside the window, registered so B on the pad closes it; focus goes back where it was.
Menu {
    id: menu
    property Item returnFocus
    popupType: Popup.Item
    font.pixelSize: Theme.body
    background: Rectangle {
        implicitWidth: 220
        radius: 8
        color: menu.Material.theme === Material.Dark ? "#2B2930" : "#F3EDF7"
        border.width: 1
        border.color: Qt.rgba(0.5, 0.5, 0.5, 0.25)
    }
    onAboutToShow: { returnFocus = ui.focusItem(); ui.popupOpened(menu) }
    onOpened: {
        if (!ui.keyboardMode || count === 0) return
        let i = Math.max(0, currentIndex)
        while (i < count && (!itemAt(i) || !itemAt(i).enabled || !itemAt(i).visible)) ++i
        if (i < count) { currentIndex = i; itemAt(i).forceActiveFocus() }
    }
    onAboutToHide: { ui.popupClosed(menu); ui.setMenuReturn(returnFocus) }
    onClosed: {
        // A sheet opened from this menu has the focus now; leave it there.
        if (ui.popupOpen) return
        if (returnFocus && returnFocus.visible) returnFocus.forceActiveFocus()
    }
}
