import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

Popup {
    id: wizard
    objectName: "pqBackupWizard"
    required property var controller
    property url selectedBackup: ""
    property url pendingSelection: ""
    property bool pickerReturned: false

    function completePicker(stage, destination) {
        if (!controller.waitingForPicker || controller.stage !== stage) return
        pendingSelection = destination
        pickerReturned = true
        consumeSelection()
    }
    function consumeSelection() {
        if (!pickerReturned || !controller.unlocked || !controller.waitingForPicker) return
        const path = pendingSelection
        pendingSelection = ""
        pickerReturned = false
        controller.finishPicker()
        if (!path.toString().length) return
        if (controller.stage === 1) {
            if (controller.save(path)) { recorded.checked = false; selectedBackup = "" }
        } else if (controller.stage === 2) {
            selectedBackup = path
        }
    }
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: parent
    width: Math.min(500, parent.width - 20)
    height: Math.min(implicitHeight, parent.height - 20)
    padding: 16
    background: Rectangle { color: "#fff8e9"; border.color: "#83694b"; radius: 8 }
    onOpened: { selectedBackup = ""; recoveryInput.clear(); controller.reset() }
    onClosed: {
        saver.close(); picker.close()
        pendingSelection = ""; pickerReturned = false; selectedBackup = ""
        recoveryInput.clear(); recorded.checked = false; controller.reset()
    }
    Connections {
        target: wizard.controller
        function onChanged() {
            if (!wizard.visible) return
            if (!wizard.controller.unlocked) {
                recoveryInput.clear()
                if (!wizard.controller.waitingForPicker) wizard.close()
            } else if (wizard.controller.stage === 0 && wizard.pickerReturned) {
                wizard.close()
            } else {
                wizard.consumeSelection()
            }
        }
    }
    FileDialog {
        id: saver; objectName: "pqSaveDialog"
        title: qsTr("Uložit novou šifrovanou zálohu")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "cathpq"
        nameFilters: [qsTr("Postkvantová záloha CATH (*.cathpq)")]
        onAccepted: wizard.completePicker(1, selectedFile)
        onRejected: wizard.completePicker(1, "")
    }
    FileDialog {
        id: picker; objectName: "pqOpenDialog"
        title: qsTr("Otevřít postkvantovou zálohu")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Postkvantová záloha CATH (*.cathpq)")]
        onAccepted: wizard.completePicker(2, selectedFile)
        onRejected: wizard.completePicker(2, "")
    }
    component Body: Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#49392f" }
    component Action: BookButton { Layout.fillWidth: true; Accessible.name: text }
    contentItem: Flickable {
        implicitHeight: body.implicitHeight
        visible: wizard.controller.unlocked
        enabled: wizard.controller.unlocked
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: body
            width: wizard.availableWidth
            spacing: 10
            Body { text: qsTr("Postkvantová záloha"); font.bold: true; font.pixelSize: 20 }
            Body {
                visible: wizard.controller.stage === 0
                text: wizard.controller.backupState === 3 ?
                    qsTr("Uložený stav zálohy nelze bezpečně načíst. Nevytvářej nový klíč.") :
                    wizard.controller.owner.length ?
                    qsTr("Tato peněženka už má ověřenou zálohu. Můžeš znovu zkontrolovat soubor a kód.") :
                    qsTr("Vytvoř samostatný klíč pro budoucí platby. K jeho obnovení budeš potřebovat šifrovaný soubor a zvlášť uložený obnovovací kód.")
            }
            Action {
                objectName: "pqCreate"
                visible: wizard.controller.stage === 0 && wizard.controller.backupState === 0
                text: qsTr("Vytvořit novou zálohu")
                onClicked: wizard.controller.generate()
            }
            Action {
                objectName: "pqUseExisting"
                visible: wizard.controller.stage === 0 && wizard.controller.backupState !== 3
                text: qsTr("Ověřit existující zálohu")
                onClicked: wizard.controller.beginRestore()
            }
            Body {
                visible: wizard.controller.stage === 1
                text: qsTr("Zapiš si celý obnovovací kód a ulož ho odděleně od souboru. Každý, kdo má obojí, může klíč obnovit.")
            }
            TextEdit {
                objectName: "pqRecoveryCode"
                Layout.fillWidth: true
                visible: wizard.controller.stage === 1
                text: wizard.controller.recoveryCode
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                font.family: "monospace"
                font.pixelSize: 17
                color: "#30221b"
                Accessible.name: qsTr("Obnovovací kód")
            }
            CheckBox {
                id: recorded; objectName: "pqCodeRecorded"
                Layout.fillWidth: true
                visible: wizard.controller.stage === 1
                text: qsTr("Uložil jsem si kód zvlášť.")
                Accessible.name: text
            }
            Action {
                objectName: "pqChooseSave"
                visible: wizard.controller.stage === 1
                enabled: recorded.checked
                text: qsTr("Uložit šifrovaný soubor")
                onClicked: if (wizard.controller.beginPicker()) saver.open()
            }
            Body {
                visible: wizard.controller.stage === 2
                text: qsTr("Pro ověření obnovy vyber uložený soubor a zadej svůj kód.")
            }
            Action {
                objectName: "pqChooseRestore"
                visible: wizard.controller.stage === 2
                text: wizard.selectedBackup.toString().length ? qsTr("Vybrat jiný soubor") : qsTr("Vybrat záložní soubor")
                onClicked: if (wizard.controller.beginPicker()) picker.open()
            }
            BookField {
                id: recoveryInput; objectName: "pqVerifyCode"
                Layout.fillWidth: true
                visible: wizard.controller.stage === 2
                maximumLength: 150
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                placeholderText: qsTr("Obnovovací kód")
                Accessible.name: placeholderText
                onAccepted: if (verify.enabled) verify.clicked()
            }
            Action {
                id: verify; objectName: "pqVerify"
                visible: wizard.controller.stage === 2
                enabled: recoveryInput.text.length > 0 && wizard.selectedBackup.toString().length > 0
                text: qsTr("Ověřit obnovení klíče")
                onClicked: {
                    if (wizard.controller.restore(wizard.selectedBackup, recoveryInput.text)) {
                        recoveryInput.clear(); wizard.selectedBackup = ""
                    }
                }
            }
            Body {
                objectName: "pqVerifiedState"
                visible: wizard.controller.stage === 3
                text: qsTr("Záloha ověřena. Obnovený klíč podepsal kontrolní zprávu. Tvoje dosavadní mince jsou stále na původních výstupech.")
            }
            Body {
                visible: wizard.controller.owner.length > 0 && (wizard.controller.stage === 0 || wizard.controller.stage === 3)
                text: qsTr("Identifikátor obnoveného klíče") + "\n" + wizard.controller.owner
                wrapMode: Text.WrapAnywhere
            }
            Body {
                objectName: "pqSetupError"
                visible: wizard.controller.error.length > 0
                color: "#812d21"
                text: {
                    switch (wizard.controller.error) {
                    case "create": return qsTr("Vytvoření klíče se nezdařilo.")
                    case "save": return qsTr("Soubor se nepodařilo bezpečně uložit. Vyber nové prázdné umístění.")
                    case "persist": return qsTr("Ověření se nepodařilo uložit do této peněženky.")
                    case "saved-persist": return qsTr("Soubor je uložený, ale místní stav se nepodařilo zapsat. Nezakládej další klíč; ověř právě uloženou zálohu.")
                    case "restore": return qsTr("Obnova se nezdařila. Zkontroluj soubor, kód a vybranou peněženku.")
                    default: return ""
                    }
                }
            }
            Action { objectName: "pqWizardClose"; text: qsTr("Zavřít"); onClicked: wizard.close() }
        }
    }
}
