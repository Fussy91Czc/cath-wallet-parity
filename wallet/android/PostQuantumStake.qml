import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
ColumnLayout {
    id: panel
    required property var controller
    readonly property var info: controller.view
    property url backup: ""
    spacing: 8
    component Note: Text {
        Layout.fillWidth: true
        color: "#564538"
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    component Action: BookButton { Layout.fillWidth: true; Accessible.name: text }
    Connections {
        target: panel.controller
        function onChanged() {
            if (!panel.info.reviewing || !panel.info.allowed) {
                secret.clear()
                panel.backup = ""
            }
        }
    }
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive) secret.clear()
        }
    }
    FileDialog {
        id: picker
        objectName: "pqStakeBackupPicker"
        title: qsTr("Vyber ověřenou postkvantovou zálohu")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Postkvantová záloha CATH (*.cathpq)")]
        onAccepted: if(panel.info.reviewing && panel.info.allowed) panel.backup=selectedFile
    }
    Note { text: info.lab ? qsTr("Postkvantový staking · pouze izolovaný LAB3 test") : qsTr("Postkvantová ochrana stakingu"); font.bold: true }
    Note { visible: !info.scheduleAvailable; text: qsTr("Ochrana stakingu zatím není aktivní na této síti.") }
    Note { text: qsTr("Ochrana existujícího vkladu zachová jistinu, odměnu i dobu uzamčení. Je dobrovolná, používá samostatný postkvantový výstup na poplatek a zveřejní vazbu na vklad a částky.") }
    Note { visible: info.scheduleAvailable && !info.allowed; text: qsTr("Odemkni peněženku, ověř postkvantovou zálohu a výslovně povol veřejné částky v Nastavení.") }
    BookField {
        id: fee
        objectName: "pqStakeFee"
        Layout.fillWidth: true
        visible: info.scheduleAvailable && !info.reviewing && !info.pending
        placeholderText: qsTr("Poplatek v CATH")
        inputMethodHints: Qt.ImhFormattedNumbersOnly
    }
    Repeater {
        model: nativeWallet.stakes
        delegate: Action {
            required property var modelData
            required property int index
            objectName: "pqStakeReview-" + index
            visible: info.scheduleAvailable && !modelData.withdrawal && !info.reviewing && !info.pending
            enabled: info.canPrepare
            text: qsTr("Zkontrolovat ochranu nebo PQ výběr · %1 CATH").arg(modelData.amount)
            onClicked: controller.preview(modelData.id,modelData.output,fee.text)
        }
    }
    Note {
        visible: info.reviewing
        text: visible ? qsTr("Vklad %1 CATH, slíbená odměna %2 CATH, konec sjednané doby %3 UTC. Poplatek %4 CATH.").arg(info.principal).arg(info.reward).arg(info.unlock).arg(info.fee) : ""
    }
    Note {
        visible: info.reviewing
        text: !visible ? "" : info.binding
            ? qsTr("Zabezpečit vlastnictví vkladu bez jeho výběru. Z odděleného výstupu %1 CATH zůstane po poplatku %2 CATH na tvém PQ klíči.").arg(info.feeInput).arg(info.output)
            : info.mature
                ? qsTr("Vybrat jistinu i celou odměnu přímo na vlastní PQ výstup %1 CATH.").arg(info.output)
                : qsTr("Předčasný výběr: celá sjednaná odměna propadne. Na vlastní PQ výstup obdržíš pouze %1 CATH po odečtení poplatku.").arg(info.output)
    }
    Note {
        visible: info.reviewing
        wrapMode: Text.WrapAnywhere
        text: visible ? qsTr("Původní vklad: %1\nVlastník PQ: %2").arg(info.deposit).arg(info.owner) : ""
    }
    Action {
        objectName: "pqStakeSelectBackup"
        visible: info.reviewing
        enabled: !info.busy
        text: qsTr("Vybrat zálohu k podpisu")
        onClicked: picker.open()
    }
    BookField {
        id: secret
        objectName: "pqStakeRecovery"
        Layout.fillWidth: true
        visible: info.reviewing
        echoMode: TextInput.Password
        maximumLength: 150
        inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        placeholderText: qsTr("Obnovovací kód zálohy")
    }
    Action {
        objectName: "pqStakeConfirm"
        visible: info.reviewing
        enabled: info.allowed && !info.busy && panel.backup.toString().length>0 && secret.text.length>0
        text: info.binding ? qsTr("Zabezpečit vklad a odeslat změnu oprávnění")
            : info.mature ? qsTr("Potvrdit postkvantový výběr")
            : qsTr("Potvrdit předčasný výběr bez odměny")
        onClicked: { controller.confirm(panel.backup,secret.text);secret.clear() }
    }
    Action {
        objectName: "pqStakeCancel"
        visible: info.reviewing
        enabled: !info.busy
        text: qsTr("Zrušit")
        onClicked: controller.cancel()
    }
    Action {
        objectName: "pqStakeReconcile"
        visible: info.pending
        enabled: info.allowed && !info.busy
        text: qsTr("Ověřit uloženou transakci a při absenci ji znovu odeslat")
        onClicked: controller.reconcile()
    }
    Note { visible: info.txid.length>0; wrapMode: Text.WrapAnywhere; text: qsTr("ID transakce: %1").arg(info.txid) }
    Note {
        objectName: "pqStakeStatus"
        text: {
            switch(info.state) {
            case "checking":return qsTr("Ověřuji stav vkladu, výstupy a poplatek…")
            case "inactive":return qsTr("Ochrana stakingu zatím není aktivní na této síti.")
            case "owner":return qsTr("Tento vklad nepatří vybranému vlastníkovi nebo záloze.")
            case "settled":return qsTr("Vklad již byl vybrán.")
            case "funds":return qsTr("Chybí samostatný zralý PQ výstup na poplatek nebo poplatek převyšuje výběr.")
            case "fee":return qsTr("Minimální poplatek podle uzlu: %1 CATH.").arg(info.minimumFee)
            case "backup":return qsTr("Záloha a kód nepotvrdily postkvantového vlastníka.")
            case "signer":return qsTr("Nativní peněženka nepotvrdila přesně schválenou změnu oprávnění.")
            case "storage":return qsTr("Uloženou transakci nelze bezpečně načíst nebo zapsat.")
            case "changed":return qsTr("Stav vkladu, výstupu nebo řetězce se změnil. Nic nového nebylo automaticky podepsáno.")
            case "invalid":return qsTr("Zkontroluj vklad, poplatek a podmínky výběru.")
            case "saved":return qsTr("Podepsané bajty jsou bezpečně uloženy.")
            case "submitted":case "pool":return qsTr("Transakce čeká na potvrzení.")
            case "protected":return qsTr("Změna oprávnění byla potvrzena. Jistina i sjednaná odměna zůstaly ve vkladu.")
            case "withdrawn":return qsTr("Postkvantový výběr byl potvrzen.")
            case "unavailable":case "uncertain":return qsTr("Výsledek nelze ověřit. Zkontroluj vlastní uzel a stejnou uloženou transakci.")
            default:return ""
            }
        }
    }
}
