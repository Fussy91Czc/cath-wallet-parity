import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property var controller
    required property bool receiving
    readonly property var info: controller.view
    property bool expanded: false
    property url archive: ""
    spacing: 8
    component Body: Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#49392f" }
    component Action: BookButton { Layout.fillWidth: true; Accessible.name: text }

    Connections {
        target: panel.controller
        function onChanged() {
            if (!panel.info.reviewing || !panel.info.allowed) { secret.clear(); panel.archive = "" }
        }
    }
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state !== Qt.ApplicationActive) secret.clear() }
    }
    FileDialog {
        id: chooser
        objectName: "pqSendBackupPicker"
        title: qsTr("Vyber ověřenou postkvantovou zálohu")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Postkvantová záloha CATH (*.cathpq)")]
        onAccepted: if (panel.info.reviewing && panel.info.allowed) panel.archive = selectedFile
    }
    Action {
        objectName: "pqSendOpen"
        visible: !panel.receiving
        enabled: info.activationHeight > 0
        text: panel.expanded ? qsTr("Skrýt postkvantovou platbu") : qsTr("Odeslat z postkvantových výstupů")
        onClicked: { panel.expanded = !panel.expanded; if (!panel.expanded) {controller.cancel();secret.clear();panel.archive=""} }
    }
    Body {objectName: "pqPaymentNetworkStatus"; visible: !panel.receiving && info.activationHeight === 0; text: qsTr("Postkvantové platby v této verzi ještě nejsou aktivovány.")}
    Body {
        visible: panel.receiving && info.address.length > 0
        text: (info.networkLab ? qsTr("Postkvantová přijímací adresa této peněženky pro soukromou síť LAB3") : qsTr("Veřejná postkvantová adresa CATH. Příchozí částky jsou veřejné. Soukromá PQ adresa ještě není podporována.")) + "\n" + info.address
        wrapMode: Text.WrapAnywhere
        objectName: "pqReceivingAddress"
    }
    Action {
        objectName: "pqCopyReceivingAddress"; visible: panel.receiving && info.address.length > 0
        text: qsTr("Kopírovat postkvantovou adresu"); onClicked: controller.copyAddress()
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !panel.receiving && panel.expanded
        Body {
            text: info.networkLab ? qsTr("Příjemce, částka, poplatek a vratka původnímu klíči budou v síti LAB3 veřejné. Platba použije jeden potvrzený a zralý postkvantový výstup.") : qsTr("Příjemce, částka, poplatek i vratka jsou veřejné. Platba využije jeden potvrzený postkvantový výstup a vyžaduje aktivní vlastní uzel.")
        }
        Body {visible: !info.allowed; text: qsTr("Pro platbu odemkni peněženku, v Nastavení výslovně povol veřejnou částku a připoj vlastní uzel správné sítě.")}
        BookField { id: dest; objectName: "pqSendDestination"; visible: !info.pending && !info.reviewing; Layout.fillWidth: true; placeholderText: info.networkLab ? qsTr("Postkvantová adresa příjemce LAB3") : qsTr("Postkvantová adresa příjemce CATH") }
        BookField { id: value; objectName: "pqSendAmount"; visible: dest.visible; Layout.fillWidth: true; inputMethodHints: Qt.ImhFormattedNumbersOnly; placeholderText: qsTr("Částka pro příjemce v CATH") }
        BookField { id: fee; objectName: "pqSendFee"; visible: dest.visible; Layout.fillWidth: true; inputMethodHints: Qt.ImhFormattedNumbersOnly; placeholderText: qsTr("Poplatek této platby v CATH") }
        Action { objectName: "pqSendReview"; visible: dest.visible; enabled: info.allowed && !info.busy; text: qsTr("Zkontrolovat postkvantovou platbu"); onClicked: controller.preview(dest.text,value.text,fee.text) }
        Body { visible: info.reviewing; wrapMode: Text.WrapAnywhere; text: visible ? qsTr("Příjemce %1 obdrží %2 CATH. Poplatek činí %3 CATH a původnímu klíči se vrátí %4 CATH. Vstup %5 má hodnotu %6 CATH.").arg(info.to).arg(info.amount).arg(info.fee).arg(info.change).arg(info.previous).arg(info.source) : "" }
        Action { objectName: "pqSendSelectBackup"; visible: info.reviewing; enabled: !info.busy; text: qsTr("Vybrat zálohu k podpisu"); onClicked: chooser.open() }
        BookField {
            id: secret; objectName: "pqSendRecoveryCode"; visible: info.reviewing; Layout.fillWidth: true
            echoMode: TextInput.Password; maximumLength: 150
            inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            placeholderText: qsTr("Obnovovací kód zálohy")
        }
        Action {
            objectName: "pqSendConfirm"; visible: info.reviewing
            enabled: info.allowed && !info.busy && panel.archive.toString().length > 0 && secret.text.length > 0
            text: qsTr("Podepsat a odeslat zobrazenou veřejnou platbu")
            onClicked: { controller.confirm(panel.archive,secret.text);secret.clear() }
        }
        Action { objectName: "pqSendClose"; visible: info.reviewing; text: qsTr("Zrušit tuto platbu"); onClicked: controller.cancel() }
        Action { objectName: "pqSendCheck"; visible: info.pending; enabled: info.allowed && !info.busy; text: qsTr("Ověřit stav uložené platby a při absenci ji znovu odeslat"); onClicked: controller.reconcile() }
        Body {visible: info.txid.length > 0; wrapMode: Text.WrapAnywhere; text: qsTr("ID postkvantové platby: %1").arg(info.txid)}
        Body {
            objectName: "pqSendStatus"
            text: {
                switch (info.state) {
                case "scanning": case "checking": return qsTr("Kontroluji výstup a potvrzený stav vlastního uzlu…")
                case "invalid": return qsTr("Zkontroluj adresu příjemce, částku a poplatek.")
                case "fee": return qsTr("Zadaný poplatek je pod odhadem uzlu (%1 CATH). Uprav poplatek a znovu zkontroluj platbu.").arg(info.minimumFee)
                case "funds": return qsTr("Žádný zralý výstup nyní nepokryje částku, poplatek i kladnou vratku.")
                case "inactive": return qsTr("Uzel zatím nepotvrdil aktivaci postkvantových plateb s vratkou.")
                case "backup": return qsTr("Soubor a kód nepotvrdily vlastnictví vybraného výstupu.")
                case "storage": return qsTr("Uloženou platbu nelze bezpečně ověřit nebo zapsat.")
                case "changed": return qsTr("Vybraný výstup už není k dispozici v ověřené historii.")
                case "unavailable":case "uncertain": return qsTr("Výsledek se nepodařilo ověřit. Zkontroluj stav stejné uložené platby.")
                case "pending":return qsTr("Podepsaná platba je bezpečně uložená.")
                case "submitted":case "pool": return qsTr("Odeslaná platba čeká na potvrzení.")
                case "confirmed": return qsTr("Uzel potvrdil platbu a její vratku.")
                default:return ""
                }
            }
        }
    }
}
