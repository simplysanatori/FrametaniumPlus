import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

ScrollPage {
    id: page
    objectName: "addPage"
    signal openApp(string appId)
    function focusDefault() { urlField.forceActiveFocus() }
    function focusUrl() { urlField.forceActiveFocus(); urlField.selectAll() }
    function searchFor(text) { urlField.text = text; urlField.forceActiveFocus() }
    function addIt(install) {
        const id = add.add(install)
        if (!id) return
        add.clear()
        page.openApp(id)
    }

    AddAppModel { id: add }

    Label { text: qsTr("Add App"); font.pixelSize: Theme.headline; font.bold: true }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 8
        spacing: 12
        FTextField {
            id: urlField
            objectName: "urlField"
            Layout.fillWidth: true
            placeholderText: qsTr("Link, owner/name or search")
            text: add.url
            onTextChanged: add.url = text
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
            onAccepted: {
                if (add.previewOk && !add.alreadyAdded) page.addIt(false)
                else add.resolveNow()
            }
            Keys.onDownPressed: (e) => {
                if (suggestionList.count > 0) suggestionList.itemAt(0).forceActiveFocus()
                else e.accepted = false
            }
        }
        FIconButton {
            iconName: "paste"
            tip: qsTr("Paste")
            onClicked: { const t = ui.clipboardText(); if (t) { urlField.text = t; urlField.forceActiveFocus() } }
        }
    }

    // ---- search results ----
    Label {
        visible: add.searching
        text: qsTr("Searching GitHub")
        color: Material.hintTextColor
    }
    Repeater {
        id: suggestionList
        model: add.suggestions
        delegate: ItemDelegate {
            id: sug
            required property var modelData
            required property int index
            Layout.fillWidth: true
            focusPolicy: Qt.StrongFocus
            font.pixelSize: Theme.body
            contentItem: RowLayout {
                spacing: 12
                LetterAvatar { letter: sug.modelData.name.charAt(0).toUpperCase(); name: sug.modelData.name; implicitWidth: 36 }
                Label { text: sug.modelData.name; font.bold: true }
                Label { text: sug.modelData.author; color: Material.hintTextColor; Layout.fillWidth: true; elide: Text.ElideRight }
            }
            onClicked: { add.pickSuggestion(index); urlField.forceActiveFocus() }
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            FocusRing { radiusHint: 4; anchors.margins: -2 }
        }
    }

    // ---- preview ----
    Label { visible: add.resolving; text: qsTr("Looking it up"); color: Material.hintTextColor }
    Label {
        visible: add.error !== ""
        text: add.error
        color: Material.color(Material.Red, Material.Shade300)
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Rectangle {
        visible: add.previewOk
        Layout.fillWidth: true
        Layout.topMargin: 8
        implicitHeight: previewRow.implicitHeight + 32
        radius: 14
        color: Material.theme === Material.Dark ? "#2B2930" : "white"
        RowLayout {
            id: previewRow
            anchors.fill: parent
            anchors.margins: 16
            spacing: 16
            LetterAvatar { letter: add.previewName.charAt(0).toUpperCase(); name: add.previewName }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label { text: add.previewName; font.pixelSize: Theme.title; font.bold: true }
                Label { text: add.previewAuthor; color: Material.hintTextColor }
                Label { text: add.previewUrl; color: Material.hintTextColor; font.pixelSize: Theme.small; elide: Text.ElideRight; Layout.fillWidth: true }
                Label {
                    visible: add.previewVersion !== ""
                    text: qsTr("Latest %1").arg(add.previewVersion)
                    Layout.topMargin: 4
                }
                Label {
                    visible: add.previewAsset !== ""
                    text: add.previewAsset
                    color: Material.hintTextColor
                    font.pixelSize: Theme.small
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
            }
            Chip { visible: add.alreadyAdded; text: qsTr("Already added"); tip: qsTr("Already in your apps") }
            Chip { visible: !add.alreadyAdded && !add.previewInstallable; text: qsTr("No Frame download"); tip: qsTr("Install on its page lets you pick a file"); tint: Material.hintTextColor }
        }
    }

    RowLayout {
        Layout.topMargin: 8
        spacing: 12
        FButton {
            text: qsTr("Add")
            enabled: add.previewOk && !add.alreadyAdded
            onClicked: page.addIt(false)
        }
        FButton {
            text: qsTr("Add and install")
            highlighted: true
            enabled: add.previewOk && !add.alreadyAdded && add.previewInstallable && add.options.kind !== "track"
            onClicked: page.addIt(true)
        }
        FButton {
            visible: add.alreadyAdded
            text: qsTr("Open")
            flat: true
            onClicked: page.openApp(add.previewId)
        }
    }

    // ---- options ----
    SectionHeader { text: qsTr("Options") }
    ChoiceRow {
        label: qsTr("Install as")
        value: add.options.kind
        choices: [{ value: "auto", text: qsTr("Auto") }, { value: "installer", text: qsTr("Its installer") },
                  { value: "library", text: qsTr("Library app") }, { value: "appimage", text: qsTr("AppImage") },
                  { value: "android", text: qsTr("Android") }, { value: "windows", text: qsTr("Windows") },
                  { value: "track", text: qsTr("Track only") }]
        onPicked: (v) => add.setOption("kind", v)
    }
    SwitchRow {
        label: qsTr("Include prereleases")
        isOn: add.options.includePrereleases
        onSwitched: (on) => add.setOption("includePrereleases", on)
    }
    SwitchRow {
        label: qsTr("Fallback to older releases")
        tip: qsTr("When the latest has no download for the Frame")
        isOn: add.options.fallbackToOlderReleases
        onSwitched: (on) => add.setOption("fallbackToOlderReleases", on)
    }
    SwitchRow {
        label: qsTr("Add to Steam")
        isOn: add.options.addToSteam
        onSwitched: (on) => add.setOption("addToSteam", on)
    }
    SwitchRow {
        label: qsTr("VR app")
        isOn: add.options.vrApp
        onSwitched: (on) => add.setOption("vrApp", on)
    }
    TextRow {
        label: qsTr("Filter downloads by regex")
        text: add.options.assetRegex
        placeholder: qsTr("arm64 Linux")
        onCommitted: (t) => add.setOption("assetRegex", t)
    }
    TextRow {
        label: qsTr("Exclude tags by regex")
        text: add.options.excludeTagsRegex
        onCommitted: (t) => add.setOption("excludeTagsRegex", t)
    }
    TextRow {
        visible: add.options.kind === "library"
        label: qsTr("Program to run")
        text: add.options.program
        placeholder: qsTr("Found automatically")
        onCommitted: (t) => add.setOption("program", t)
    }
    TextRow {
        label: qsTr("Processes to watch")
        tip: qsTr("Never updates while one of these runs")
        text: add.options.processes
        placeholder: qsTr("name, name")
        onCommitted: (t) => add.setOption("processes", t)
    }
}
