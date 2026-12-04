import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Install a file the default pick didn't take (no Frame download, or a track-only app). The choice becomes the
// app's download filter, so updates take the same kind of file.
Sheet {
    id: sheet
    property var detail
    property string tag
    property var files: []
    property bool noLepton: false   // an APK is listed and Lepton isn't installed
    title: qsTr("Pick a download")
    function ask(t) {
        tag = detail.downloadsTag(t)
        files = detail.downloads(t)
        noLepton = files.some(f => f.fit === "android") && !detail.leptonInstalled()
        open()
    }
    Label {
        visible: sheet.detail && sheet.detail.noFrameDownload
        text: qsTr("It doesn't look like there's a Frame download. Install anyway?")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Label {
        visible: sheet.noLepton
        text: qsTr("Install Lepton from Steam → Library → Tools first")
        color: Material.color(Material.Orange, Material.Shade300)
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Label {
        text: sheet.tag
        color: Material.hintTextColor
        font.pixelSize: Theme.small
    }
    Label {
        visible: sheet.files.length === 0
        text: qsTr("No file in this release can be installed here.")
        color: Material.hintTextColor
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Repeater {
        model: sheet.files
        delegate: ItemDelegate {
            id: file
            required property var modelData
            Layout.fillWidth: true
            focusPolicy: Qt.StrongFocus
            onClicked: { sheet.answer(); sheet.detail.installFile(sheet.tag, modelData.name) }
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            contentItem: RowLayout {
                spacing: 10
                Label {
                    text: file.modelData.name
                    font.family: "monospace"
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
                Label { text: file.modelData.size; color: Material.hintTextColor; font.pixelSize: Theme.small }
                Chip { visible: file.modelData.recommended; text: qsTr("Recommended"); filled: true; tip: qsTr("The download Frametanium Plus would pick") }
                Chip {
                    visible: file.modelData.fit === "x86"
                    text: qsTr("x86-64")
                    tip: qsTr("Runs through FEX translation: slower, and some apps don't work")
                    tint: Material.color(Material.Orange, Material.Shade300)
                }
                Chip {
                    visible: file.modelData.fit === "windows"
                    text: qsTr("Windows")
                    tip: qsTr("Runs through Proton")
                    tint: Material.color(Material.Orange, Material.Shade300)
                }
                Chip {
                    visible: file.modelData.fit === "android"
                    text: qsTr("Android")
                    tip: qsTr("Runs through Lepton, Valve's Android runtime. Quest VR games may need FramePort's patches")
                    tint: Material.color(Material.Orange, Material.Shade300)
                }
            }
            FocusRing { radiusHint: 4; anchors.margins: -2 }
        }
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        Layout.topMargin: 8
        FButton { text: qsTr("Cancel"); flat: true; onClicked: sheet.close() }
    }
}
