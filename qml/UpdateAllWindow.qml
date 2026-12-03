import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// --update-all: check, list the updates with a % bar each, install them, close when done.
// If something failed it stays open until B or Esc.
ApplicationWindow {
    id: window
    visible: true
    width: 760
    height: 520
    title: qsTr("Frametanium Plus: Update All")
    Material.theme: appSettings.theme === "dark" ? Material.Dark : appSettings.theme === "system" ? Material.System : Material.Light
    Material.accent: Material.theme === Material.Dark ? "#CFBCFF" : "#6438B5"
    Material.primary: Material.accent
    color: Material.theme === Material.Dark ? "#1C1B1F" : "#F6F1FD"
    font.pixelSize: Theme.body

    // checking → updating → done | failed | nothing
    property string phase: "checking"
    property int failed: 0
    onPhaseChanged: if (phase === "failed") Qt.callLater(() => closeButton.forceActiveFocus())
    ListModel { id: rows }   // appId, name, from, to, state (waiting|busy|done|skipped|failed), message

    function rowOf(id) { for (let i = 0; i < rows.count; ++i) if (rows.get(i).appId === id) return i; return -1 }
    function finish() {
        if (failed > 0) { phase = "failed"; return }
        phase = rows.count > 0 ? "done" : "nothing"
        closeTimer.start()
    }
    function back() {
        const p = ui.topPopup()
        if (p) { p.close(); return }
        if (phase === "failed" || phase === "done" || phase === "nothing") Qt.quit()
    }

    Timer { id: closeTimer; interval: 2500; onTriggered: Qt.quit() }

    Connections {
        target: jobs
        function onGlobalChanged() {
            if (window.phase === "checking" && !jobs.checking) {
                const ups = appsModel.updates()
                for (const u of ups) rows.append({ appId: u.appId, name: u.name, from: u.from, to: u.to, state: "waiting", message: "" })
                if (rows.count === 0) { window.finish(); return }
                window.phase = "updating"
                jobs.updateAll()
            } else if (window.phase === "updating" && !jobs.updatingAll) {
                window.finish()
            }
        }
        function onAppProgressChanged(appId) {
            const i = window.rowOf(appId)
            if (i >= 0 && jobs.isBusy(appId)) rows.setProperty(i, "state", "busy")
        }
        function onAppDone(appId, ok, message) {
            if (window.phase !== "updating") return
            const i = window.rowOf(appId)
            if (i < 0) return
            const skipped = ok && message.startsWith("skipped: ")
            rows.setProperty(i, "state", skipped ? "skipped" : ok ? "done" : "failed")
            rows.setProperty(i, "message", skipped ? qsTr("Skipped: %1").arg(message.substring(9)) : message)
            if (!ok) window.failed++
        }
    }

    FocusScope {
        anchors.fill: parent
        focus: true
        Keys.onPressed: (e) => { if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) { window.back(); e.accepted = true } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 12
            Label { text: qsTr("Update All"); font.pixelSize: Theme.headline; font.bold: true }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: window.phase === "failed" ? Material.color(Material.Red, Material.Shade300) : Material.foreground
                text: window.phase === "checking" ? qsTr("Checking for updates")
                    : window.phase === "updating" ? (rows.count === 1 ? qsTr("Updating 1 app") : qsTr("Updating %1 apps").arg(rows.count))
                    : window.phase === "nothing" ? qsTr("Everything is up to date. Closing.")
                    : window.phase === "done" ? qsTr("Done. Closing.")
                    : (window.failed === 1 ? qsTr("1 update failed. Press B or Esc to close.") : qsTr("%1 updates failed. Press B or Esc to close.").arg(window.failed))
            }
            PercentBar {
                Layout.fillWidth: true
                visible: window.phase === "checking" || window.phase === "updating"
                percent: window.phase === "checking" ? jobs.checkPercent : jobs.updateAllPercent
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 10
                model: rows
                delegate: ColumnLayout {
                    id: r
                    required property string appId
                    required property string name
                    required property string from
                    required property string to
                    required property string state
                    required property string message
                    width: ListView.view.width
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: r.name; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: r.from + "  →  " + r.to; color: Material.hintTextColor }
                        Icon {
                            visible: r.state === "done" || r.state === "failed"
                            name: r.state === "done" ? "check" : "error"
                            color: r.state === "done" ? Material.accent : Material.color(Material.Red, Material.Shade300)
                            implicitWidth: Theme.icon; implicitHeight: Theme.icon
                        }
                    }
                    PercentBar {
                        Layout.fillWidth: true
                        visible: r.state === "busy" || r.state === "waiting"
                        percent: { jobs.updateAllPercent; return jobs.percentOf(r.appId) }
                        step: { jobs.updateAllPercent; return r.state === "waiting" ? qsTr("Waiting") : jobs.stepOf(r.appId) }
                    }
                    Label {
                        visible: (r.state === "failed" || r.state === "skipped") && r.message !== ""
                        text: r.message
                        color: r.state === "skipped" ? Material.hintTextColor : Material.color(Material.Red, Material.Shade300)
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                        font.pixelSize: Theme.small
                    }
                }
            }
            FButton {
                id: closeButton
                Layout.alignment: Qt.AlignRight
                visible: window.phase === "failed"
                text: qsTr("Close")
                onClicked: Qt.quit()
            }
        }
    }

    Connections {
        target: gamepad
        function onAction(name) { ui.keyboardMode = true; if (name === "back") window.back() }
    }
    ConfirmSheets {}

    Component.onCompleted: jobs.checkAll()
}
