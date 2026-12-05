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

    function showIfEligible() {
        if (eligible && reminderEnabled && !shownThisSession) {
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
    Component.onCompleted: Qt.callLater(showIfEligible)
    onClosed: {
        if (automaticNotice && eligible && reminderEnabled) dismissReminder()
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
                text: qsTr("Postkvantové převody CATH jsou ve vývoji. V této verzi ještě nelze přesunout mince na postkvantovou adresu.")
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
                objectName: "closeProtection"
                Layout.fillWidth: true
                text: notice.automaticNotice ? qsTr("Teď ne") : qsTr("Zavřít")
                Accessible.name: text
                onClicked: notice.close()
            }
        }
    }
}
