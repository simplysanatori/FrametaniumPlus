import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A scrolling page with a centred column. The focused control is scrolled into view by Main.
Item {
    id: page
    default property alias content: column.data
    property alias flickable: flick
    property alias column: column
    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + 48
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: column
            x: Math.max(Theme.pageMargin, (flick.width - width) / 2)
            y: 16
            width: Math.min(flick.width - 2 * Theme.pageMargin, Theme.maxContentWidth)
            spacing: 6
        }
    }
}
