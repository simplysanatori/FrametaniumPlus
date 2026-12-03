import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

TextField {
    id: control
    font.pixelSize: Theme.body
    selectByMouse: true
    FocusRing { radiusHint: 6 }
}
