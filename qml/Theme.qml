pragma Singleton
import QtQuick

// Sizes for the whole app. Text size (Settings) scales everything that holds text.
QtObject {
    readonly property real scale: appSettings.textScale
    readonly property int body: Math.round(18 * scale)
    readonly property int small: Math.round(15 * scale)
    readonly property int title: Math.round(22 * scale)
    readonly property int chipHeight: Math.round(26 * scale)
    readonly property int headline: Math.round(30 * scale)
    readonly property int rowHeight: Math.round(56 * scale)
    readonly property int icon: Math.round(24 * Math.max(1, scale * 0.9))
    readonly property int pageMargin: 24
    readonly property int maxContentWidth: 980
    readonly property int focusWidth: 3
}
