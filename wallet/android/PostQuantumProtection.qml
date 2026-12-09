import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: notice
    objectName: "postQuantumProtection"
    required property bool eligible
    required property bool reminderEnabled
    property bool shownThisSession: false
    property bool automaticNotice: false
    signal dismissReminder()
    property bool setupAvailable: false
    property bool setupUnlocked: false
    property int backupState: 0
    property bool publicScheduleAvailable: false
    signal setupRequested()

    function showIfEligible() {
        if (eligible && reminderEnabled && !shownThisSession && backupState === 0) {
            shownThisSession = true
            automaticNotice = true
            open()
        }
    }
    function openFromSettings() {
        shownThisSession = true
        automaticNotice = false
        open()
    }
    onEligibleChanged: {
        if (eligible) Qt.callLater(showIfEligible)
        else if (visible) close()
    }
    onBackupStateChanged: {
        if (automaticNotice && backupState !== 0) { automaticNotice = false; close() }
        else if (backupState === 0) Qt.callLater(showIfEligible)
    }
    Component.onCompleted: Qt.callLater(showIfEligible)
    onClosed: {
        if (automaticNotice && eligible && reminderEnabled && backupState === 0) dismissReminder()
        automaticNotice = false
    }

    anchors.centerIn: parent
    width: Math.min(420, parent.width - 24)
    height: Math.min(implicitHeight, parent.height - 24)
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    padding: 18
    background: Rectangle { color: "#fff8e9"; border.color: "#83694b"; radius: 8 }
    contentItem: Flickable {
        implicitHeight: details.implicitHeight
        contentHeight: details.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: details
            width: notice.availableWidth
            spacing: 10
            PostQuantumBadge {}
            Text {
                Layout.fillWidth: true
                text: qsTr("Postkvantová ochrana")
                font.bold: true
                font.pixelSize: 20
                color: "#30221b"
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                objectName: "pqProtectionNetworkStatus"
                text: notice.publicScheduleAvailable ? qsTr("Veřejná migrace vyžaduje ověření aktivace vlastním uzlem, ověřenou zálohu a tvůj výslovný souhlas. Soukromá varianta se tím neaktivuje.") : qsTr("Hlavní síť zatím nemá aktivovanou postkvantovou ochranu. Ověřená záloha připraví klíč, ale sama mince nechrání.")
                color: "#49392f"
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: notice.automaticNotice
                text: qsTr("Pokud nabídku odložíš, znovu ji otevřeš v Nastavení.")
                wrapMode: Text.Wrap
                color: "#49392f"
            }
            BookButton {
                objectName: "openPqBackupWizard"
                Layout.fillWidth: true
                visible: notice.setupAvailable
                enabled: notice.setupUnlocked
                text: notice.backupState === 2 ? qsTr("Znovu ověřit existující zálohu")
                    : notice.backupState === 1 ? qsTr("Dokončit ověření uložené zálohy")
                    : qsTr("Připravit nebo ověřit zálohu")
                Accessible.name: text
                onClicked: { notice.automaticNotice = false; notice.setupRequested() }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: "#49392f"
                visible: !notice.setupAvailable || !notice.setupUnlocked
                text: notice.setupAvailable ? qsTr("Pro přípravu zálohy odemkni peněženku.")
                                            : qsTr("Toto sestavení nepodporuje přípravu postkvantové zálohy.")
            }
            BookButton {
                objectName: "closeProtection"
                Layout.fillWidth: true
                text: notice.automaticNotice ? qsTr("Teď ne") : qsTr("Zavřít")
                Accessible.name: text
                onClicked: notice.close()
            }
        }
    }
}
