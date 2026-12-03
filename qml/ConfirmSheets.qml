import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The questions a job can ask (needsConfirm), one at a time from jobs.pendingConfirm.
// Closing a sheet any other way answers "no", so the job never hangs.
Item {
    id: root
    property var ask: jobs.pendingConfirm
    onAskChanged: Qt.callLater(sync)

    function sync() {
        const kind = ask && ask.kind ? ask.kind : ""
        const sheets = { trust: trustSheet, asset: pickSheet, program: pickSheet, close: closeSheet }
        for (const k in sheets) {
            const s = sheets[k]
            if (s.opened && (s !== sheets[kind] || s.job !== ask.job)) { s.answered = true; s.close() }
        }
        const target = sheets[kind]
        if (target && !target.opened && !target.visible) { target.job = ask.job; target.open() }
    }
    function reply(sheet, value) {
        sheet.answered = true
        jobs.answer(value)
        sheet.close()
    }

    Sheet {
        id: trustSheet
        property string job
        title: qsTr("Run its installer?")
        initialFocus: trustButton
        onDismissed: jobs.answer("no")
        onClosed: Qt.callLater(root.sync)
        Label {
            text: qsTr("%1 comes with its own install script.").arg(root.ask.appName || "")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label { text: root.ask.repo || ""; color: Material.hintTextColor; font.pixelSize: Theme.small }
        Label { text: root.ask.scriptPath || ""; font.family: "monospace"; font.pixelSize: Theme.small; Layout.fillWidth: true; elide: Text.ElideMiddle }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: lines.implicitHeight + 20
            radius: 8
            color: Material.theme === Material.Dark ? "#121212" : "#f1eef6"
            Label {
                id: lines
                x: 12; y: 10
                width: parent.width - 24
                text: root.ask.firstLines || ""
                font.family: "monospace"
                font.pixelSize: Theme.small
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 12
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }
        Label {
            text: qsTr("Later updates of this app run its installer without asking again.")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            font.pixelSize: Theme.small
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 8
            spacing: 12
            FButton { text: qsTr("Cancel"); flat: true; onClicked: root.reply(trustSheet, "no") }
            FButton { id: trustButton; text: qsTr("Trust and install"); highlighted: true; onClicked: root.reply(trustSheet, "yes") }
        }
    }

    Sheet {
        id: pickSheet
        property string job
        title: root.ask.kind === "program" ? qsTr("Pick the program to run") : qsTr("Pick a download")
        onDismissed: jobs.answer("no")
        onClosed: Qt.callLater(root.sync)
        Label {
            text: root.ask.appName || ""
            color: Material.hintTextColor
            Layout.fillWidth: true
        }
        Repeater {
            model: root.ask.choices || []
            delegate: ItemDelegate {
                id: choice
                required property string modelData
                Layout.fillWidth: true
                focusPolicy: Qt.StrongFocus
                text: modelData
                font.pixelSize: Theme.body
                font.family: "monospace"
                onClicked: root.reply(pickSheet, modelData)
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                FocusRing { radiusHint: 4; anchors.margins: -2 }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 8
            FButton { text: qsTr("Cancel"); flat: true; onClicked: root.reply(pickSheet, "no") }
        }
    }

    Sheet {
        id: closeSheet
        property string job
        title: qsTr("Close %1 first").arg(root.ask.appName || "")
        initialFocus: continueButton
        onDismissed: jobs.answer("no")
        onClosed: Qt.callLater(root.sync)
        Label {
            text: qsTr("It's running. Close it, then press Continue.")
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            visible: (root.ask.process || "") !== ""
            text: root.ask.process || ""
            font.family: "monospace"
            font.pixelSize: Theme.small
            color: Material.hintTextColor
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 8
            spacing: 12
            FButton { text: qsTr("Cancel"); flat: true; onClicked: root.reply(closeSheet, "no") }
            FButton { id: continueButton; text: qsTr("Continue"); highlighted: true; onClicked: root.reply(closeSheet, "yes") }
        }
    }
}
