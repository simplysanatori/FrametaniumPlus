import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import FrametaniumPlus

Item {
    id: page
    objectName: "appPage"
    property string appId
    signal openArt(string appId)
    function focusDefault() {
        for (const b of [primaryButton, cancelButton, bar.backButton])
            if (b.visible && b.enabled) { b.forceActiveFocus(); return }
    }
    function close() { if (StackView.view) StackView.view.pop() }
    // No Frame download by the default pick (or track only): pick the file.
    function installTag(tag) { if (d.needsPick) pickSheet.ask(tag); else d.install(tag) }
    StackView.onActivated: Qt.callLater(focusDefault)
    Keys.onMenuPressed: moreButton.clicked()

    AppDetail { id: d; appId: page.appId; onRemoved: page.close() }

    readonly property string primaryText: !d.installed ? qsTr("Install")
        : d.trackOnly ? qsTr("Pick a download")
        : d.devBuild ? qsTr("Install %1").arg(d.latestVersion)
        : d.hasUpdate ? qsTr("Update to %1").arg(d.latestVersion)
        : qsTr("Reinstall")
    readonly property var latestRelease: d.releases.length > 0 ? d.releases[0] : null

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        AppBar {
            id: bar
            title: d.name
            onBackClicked: page.close()
            FIconButton {
                id: moreButton
                iconName: "more"
                tip: qsTr("More")
                onClicked: moreMenu.popup(moreButton, moreButton.width - moreMenu.width, moreButton.height)
            }
        }

        ScrollPage {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true

            // ---- header ----
            RowLayout {
                spacing: 20
                Layout.fillWidth: true
                LetterAvatar { letter: d.letter; name: d.name; implicitWidth: 84 }
                ColumnLayout {
                    spacing: 2
                    Layout.fillWidth: true
                    Label { text: d.name; font.pixelSize: Theme.headline; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label { text: d.author; color: Material.hintTextColor }
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 6
                        Chip { visible: d.hasUpdate; text: qsTr("Update"); tip: qsTr("%1 is out").arg(d.latestVersion); filled: true }
                        Chip { visible: d.devBuild; text: qsTr("Dev build"); tip: qsTr("A development build. Update All skips it."); tint: Material.theme === Material.Dark ? Material.color(Material.Amber) : "#8A5A00" }
                        Chip { visible: d.trackOnly; text: qsTr("Track only"); tip: d.note !== "" ? d.note.charAt(0).toUpperCase() + d.note.slice(1) : qsTr("Shows new releases. Pick a download to install it here."); tint: Material.hintTextColor }
                        Chip { visible: d.installed && !d.verified && !d.trackOnly; text: qsTr("Not verified"); tip: qsTr("No checksum to check the installed download against"); tint: Material.color(Material.Orange, Material.Shade300) }
                        Chip { visible: d.pinned; text: qsTr("Pinned"); tip: qsTr("Pinned to the top of Apps"); tint: Material.hintTextColor }
                    }
                }
            }

            Rectangle {
                visible: d.error !== ""
                Layout.fillWidth: true
                Layout.topMargin: 8
                implicitHeight: errorRow.implicitHeight + 24
                radius: 10
                color: Qt.rgba(0.9, 0.2, 0.2, 0.15)
                border.color: Material.color(Material.Red, Material.Shade300)
                RowLayout {
                    id: errorRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12
                    Icon { name: "error"; color: Material.color(Material.Red, Material.Shade300); implicitWidth: Theme.icon; implicitHeight: Theme.icon }
                    Label { text: d.error; wrapMode: Text.Wrap; Layout.fillWidth: true }
                }
            }
            Label { visible: d.note !== ""; text: d.note; color: Material.hintTextColor; Layout.topMargin: 6 }

            // ---- versions ----
            GridLayout {
                columns: 2
                columnSpacing: 24
                rowSpacing: 4
                Layout.topMargin: 12
                Label { text: qsTr("Installed"); color: Material.hintTextColor }
                Label { text: d.installed ? d.installedVersion + (d.installedDate ? "  ·  " + d.installedDate : "") : d.trackOnly ? qsTr("Unknown") : qsTr("Not installed") }
                Label { text: qsTr("Latest"); color: Material.hintTextColor }
                Label { text: d.latestVersion ? d.latestVersion + (d.latestDate ? "  ·  " + d.latestDate : "") : qsTr("Unknown") }
                Label { text: qsTr("Last checked"); color: Material.hintTextColor }
                Label { text: d.lastCheck }
                Label { visible: d.installed; text: qsTr("Installed as"); color: Material.hintTextColor }
                Label { visible: d.installed; text: d.kindLabel }
            }

            PercentBar {
                visible: d.busy
                Layout.fillWidth: true
                Layout.topMargin: 8
                percent: d.percent
                step: d.step
            }

            // ---- actions ----
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: 12
                spacing: 12
                FButton {
                    id: primaryButton
                    enabled: !d.busy
                    highlighted: true
                    text: page.primaryText
                    onClicked: page.installTag("")
                }
                FButton {
                    id: cancelButton
                    visible: d.busy
                    text: qsTr("Cancel")
                    flat: true
                    onClicked: d.cancel()
                }
                FButton {
                    visible: d.installed && d.previousVersion !== "" && !d.trackOnly
                    enabled: !d.busy
                    text: qsTr("Roll back to %1").arg(d.previousVersion)
                    onClicked: d.rollback()
                }
                FButton {
                    visible: d.hasUpdate || (d.trackOnly && d.installedVersion !== d.latestVersion)
                    enabled: !d.busy
                    text: qsTr("Mark as updated")
                    tip: qsTr("Hide this update without installing it")
                    flat: true
                    onClicked: d.markUpdated()
                }
                FButton {
                    text: qsTr("Check for updates")
                    flat: true
                    enabled: !d.busy
                    onClicked: d.check()
                }
            }

            // ---- release notes ----
            SectionHeader { text: page.latestRelease ? qsTr("What's new in %1").arg(page.latestRelease.title) : qsTr("What's new") }
            Label {
                visible: d.releasesLoading
                text: qsTr("Loading releases")
                color: Material.hintTextColor
            }
            Label {
                visible: d.releasesError !== ""
                text: d.releasesError
                color: Material.color(Material.Red, Material.Shade300)
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Label {
                visible: page.latestRelease !== null
                text: page.latestRelease ? page.latestRelease.date : ""
                color: Material.hintTextColor
                font.pixelSize: Theme.small
            }
            Label {
                visible: page.latestRelease !== null
                Layout.fillWidth: true
                textFormat: Text.MarkdownText
                wrapMode: Text.Wrap
                text: page.latestRelease ? (page.latestRelease.notes || qsTr("No release notes.")) : ""
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }

            // ---- other versions ----
            SectionHeader { visible: d.releases.length > 0 && !d.trackOnly; text: qsTr("Install another version") }
            Repeater {
                model: d.trackOnly ? [] : d.releases
                delegate: RowLayout {
                    id: rel
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12
                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true
                        RowLayout {
                            spacing: 8
                            Label { text: rel.modelData.title; font.bold: true }
                            Chip { visible: rel.modelData.prerelease; text: qsTr("Prerelease"); tip: qsTr("Marked as a pre-release"); tint: Material.theme === Material.Dark ? Material.color(Material.Amber) : "#8A5A00" }
                            Chip { visible: rel.modelData.isInstalled; text: qsTr("Installed"); tip: qsTr("The version on this Frame"); tint: (Material.theme === Material.Dark ? "#EFB8C8" : "#7D5260") }
                        }
                        Label { text: rel.modelData.date; color: Material.hintTextColor; font.pixelSize: Theme.small }
                    }
                    FButton {
                        text: rel.modelData.isInstalled ? qsTr("Reinstall") : qsTr("Install")
                        flat: true
                        enabled: !d.busy
                        onClicked: page.installTag(rel.modelData.tag)
                    }
                }
            }

            // ---- Steam ----
            SectionHeader { visible: d.steamVisible; text: qsTr("Steam library") }
            RowLayout {
                visible: d.steamVisible
                Layout.fillWidth: true
                spacing: 12
                Icon { name: "steam"; color: d.inSteam ? Material.accent : Material.hintTextColor; implicitWidth: Theme.icon; implicitHeight: Theme.icon }
                Label {
                    text: d.inSteam ? qsTr("In your Steam library") : qsTr("Not in your Steam library")
                    Layout.fillWidth: true
                }
                FButton {
                    visible: d.inSteam
                    text: qsTr("Pick art")
                    flat: true
                    enabled: !d.busy
                    onClicked: page.openArt(d.appId)
                }
                FButton {
                    text: d.inSteam ? qsTr("Remove from Steam") : qsTr("Add to Steam")
                    flat: d.inSteam
                    enabled: !d.busy
                    onClicked: d.inSteam ? d.removeFromSteam() : d.addToSteam()
                }
            }

            // ---- options ----
            SectionHeader { text: qsTr("Options") }
            ChoiceRow {
                label: qsTr("Install as")
                tip: qsTr("How updates go on the Frame")
                value: d.options.kind
                choices: [{ value: "auto", text: qsTr("Auto") }, { value: "installer", text: qsTr("Its installer") },
                          { value: "library", text: qsTr("Library app") }, { value: "appimage", text: qsTr("AppImage") },
                          { value: "android", text: qsTr("Android app (Lepton)") }, { value: "windows", text: qsTr("Windows (Proton)") },
                          { value: "track", text: qsTr("Track only") }]
                onPicked: (v) => { d.setOption("kind", v); d.setOption("trackOnly", v === "track") }
            }
            SwitchRow {
                label: qsTr("Include prereleases")
                tip: qsTr("Also update to pre-releases")
                isOn: d.options.includePrereleases
                onSwitched: (on) => d.setOption("includePrereleases", on)
            }
            SwitchRow {
                label: qsTr("Fallback to older releases")
                tip: qsTr("When the latest has no download for the Frame")
                isOn: d.options.fallbackToOlderReleases
                onSwitched: (on) => d.setOption("fallbackToOlderReleases", on)
            }
            SwitchRow {
                label: qsTr("Add to Steam")
                tip: qsTr("Give it an entry in the Steam library")
                // Android and Windows apps only start from Steam: they always get an entry.
                visible: d.kind !== "installer" && ["android", "windows"].indexOf(d.kind) < 0
                         && ["android", "windows"].indexOf(d.options.kind) < 0
                isOn: d.options.addToSteam
                onSwitched: (on) => d.setOption("addToSteam", on)
            }
            SwitchRow {
                label: qsTr("VR app")
                tip: qsTr("Steam starts it in the headset, not in a window")
                visible: d.steamVisible
                isOn: d.options.vrApp
                onSwitched: (on) => d.setOption("vrApp", on)
            }
            SwitchRow {
                label: qsTr("Pinned")
                tip: qsTr("Keep it at the top of Apps")
                isOn: d.pinned
                onSwitched: (on) => d.setPinned(on)
            }
            TextRow {
                label: qsTr("Filter downloads by regex")
                tip: qsTr("Which download to use when a release has several")
                text: d.options.assetRegex
                placeholder: qsTr("arm64 Linux")
                onCommitted: (t) => { if (t !== d.options.assetRegex) d.setOption("assetRegex", t) }
            }
            TextRow {
                label: qsTr("Exclude tags by regex")
                tip: qsTr("Skip releases whose tag matches")
                text: d.options.excludeTagsRegex
                onCommitted: (t) => { if (t !== d.options.excludeTagsRegex) d.setOption("excludeTagsRegex", t) }
            }
            TextRow {
                visible: ["library", "windows"].indexOf(d.options.kind) >= 0 || ["library", "windows"].indexOf(d.kind) >= 0
                label: qsTr("Program to run")
                tip: qsTr("What the Steam entry starts")
                text: d.options.program
                placeholder: qsTr("Found automatically")
                onCommitted: (t) => { if (t !== d.options.program) d.setOption("program", t) }
            }
            TextRow {
                label: qsTr("Processes to watch")
                tip: qsTr("Never updates while one of these runs")
                text: d.options.processes
                placeholder: qsTr("name, name")
                onCommitted: (t) => { if (t !== d.options.processes) d.setOption("processes", t) }
            }

            // ---- categories ----
            SectionHeader { text: qsTr("Categories") }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Label { visible: d.categories.length === 0; text: qsTr("None"); color: Material.hintTextColor }
                    Repeater {
                        model: d.categories
                        Chip { required property string modelData; text: modelData; tint: (Material.theme === Material.Dark ? "#EFB8C8" : "#7D5260") }
                    }
                }
                FButton { text: qsTr("Edit"); flat: true; onClicked: categoriesSheet.edit() }
            }

            // ---- repo ----
            SectionHeader { text: qsTr("Repo") }
            RowLayout {
                spacing: 20
                Layout.fillWidth: true
                QrItem { text: d.url; implicitWidth: 200; implicitHeight: 200 }
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { text: d.url; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                    Label { text: qsTr("Scan with your phone to open it."); color: Material.hintTextColor; font.pixelSize: Theme.small }
                }
            }

            FButton {
                Layout.topMargin: 20
                text: d.installed ? qsTr("Uninstall") : qsTr("Remove")
                Material.accent: Material.Red
                highlighted: true
                enabled: !d.busy
                onClicked: removeSheet.ask(d.appId, d.name)
            }
        }
    }

    FMenu {
        id: moreMenu
        width: 300
        MenuItem { text: qsTr("Check for updates"); enabled: !d.busy; onTriggered: d.check() }
        MenuItem { text: d.pinned ? qsTr("Unpin") : qsTr("Pin to top"); onTriggered: d.setPinned(!d.pinned) }
        MenuItem { text: qsTr("Mark as updated"); enabled: d.hasUpdate; onTriggered: d.markUpdated() }
        MenuItem { text: qsTr("Edit categories"); onTriggered: categoriesSheet.edit() }
        MenuSeparator {}
        MenuItem { text: d.installed ? qsTr("Uninstall") : qsTr("Remove"); enabled: !d.busy; onTriggered: removeSheet.ask(d.appId, d.name) }
    }
    RemoveSheet { id: removeSheet }
    PickDownloadSheet { id: pickSheet; detail: d }
    CategoriesSheet {
        id: categoriesSheet
        current: d.categories
        onSave: (cats) => d.setCategories(cats)
    }
}
