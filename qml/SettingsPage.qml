import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ScrollPage {
    id: page
    objectName: "settingsPage"
    function focusDefault() { themeRow.forceActiveFocus() }

    Label { text: qsTr("Settings"); font.pixelSize: Theme.headline; font.bold: true }

    SectionHeader { text: qsTr("Look") }
    ChoiceRow {
        id: themeRow
        label: qsTr("Theme")
        value: appSettings.theme
        choices: [{ value: "dark", text: qsTr("Dark") }, { value: "light", text: qsTr("Light") }, { value: "system", text: qsTr("System") }]
        onPicked: (v) => appSettings.theme = v
    }
    ChoiceRow {
        label: qsTr("Text size")
        value: appSettings.textScale
        choices: [{ value: 0.85, text: qsTr("Small") }, { value: 1.0, text: qsTr("Normal") },
                  { value: 1.2, text: qsTr("Large") }, { value: 1.4, text: qsTr("Extra large") }]
        onPicked: (v) => appSettings.textScale = v
    }

    SectionHeader { text: qsTr("Updates") }
    SwitchRow {
        label: qsTr("Check for updates on start")
        isOn: appSettings.checkOnStart
        onSwitched: (on) => appSettings.checkOnStart = on
    }
    ChoiceRow {
        label: qsTr("In the background")
        tip: qsTr("Starts with the Frame, then every 6 hours. Waits while a game runs.")
        value: appSettings.background
        choices: [{ value: "off", text: qsTr("Off") }, { value: "check", text: qsTr("Check") },
                  { value: "install", text: qsTr("Check and install") }]
        onPicked: (v) => appSettings.background = v
    }
    SwitchRow {
        label: qsTr("Include prereleases by default")
        tip: qsTr("For apps you add from now on")
        isOn: appSettings.prereleasesByDefault
        onSwitched: (on) => appSettings.prereleasesByDefault = on
    }
    SwitchRow {
        label: qsTr("Keep the previous version")
        tip: qsTr("Needed for Roll back")
        isOn: appSettings.keepPreviousVersion
        onSwitched: (on) => appSettings.keepPreviousVersion = on
    }

    SectionHeader { text: qsTr("Steam library") }
    SwitchRow {
        label: qsTr("Add new apps to Steam")
        isOn: appSettings.addToSteamByDefault
        onSwitched: (on) => appSettings.addToSteamByDefault = on
    }
    SwitchRow {
        label: qsTr("Fetch art automatically")
        tip: qsTr("From SteamGridDB")
        isOn: appSettings.fetchArtAutomatically
        onSwitched: (on) => appSettings.fetchArtAutomatically = on
    }

    SectionHeader { text: qsTr("Keys") }
    KeyRow {
        label: qsTr("GitHub token")
        tip: qsTr("Optional. Only needed for many checks an hour. Fine-grained, read-only, no permissions.")
        isSet: appSettings.hasGithubToken
        onSave: (t) => appSettings.setGithubToken(t)
    }
    KeyRow {
        label: qsTr("SteamGridDB key")
        tip: qsTr("For art. From steamgriddb.com, Preferences, API.")
        isSet: appSettings.hasSteamGridDbKey
        onSave: (t) => appSettings.setSteamGridDbKey(t)
    }

    SectionHeader { text: qsTr("About") }
    Label {
        text: qsTr("Frametanium Plus %1").arg(ui.version) + (ui.fake ? "  ·  " + qsTr("test data") : "")
        color: Material.hintTextColor
        Layout.topMargin: 4
    }
    Label {
        text: gamepad.connected ? qsTr("Controller: %1").arg(gamepad.name) : qsTr("No controller")
        color: Material.hintTextColor
    }
}
