import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: pane
    property string mode: ""
    property url chosenFile
    property string inputError: ""
    readonly property bool personal: mode === "personal" || mode === "backup"
    signal finished()
    spacing: 8
    function reset() {
        mode = ""
        chosenFile = ""
        inputError = ""
        clearSecrets()
    }
    function clearSecrets() {
        password.clear()
        passwordAgain.clear()
        custom.clear()
        customAgain.clear()
    }
    function begin(choice) {
        reset()
        mode = choice
    }
    component Line: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: "#564538"
        font.pixelSize: 15
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    component Secret: BookField {
        Layout.fillWidth: true
        echoMode: TextInput.Password
        maximumLength: 2048
        selectByMouse: false
        inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        Accessible.name: placeholderText
    }
    Connections {
        target: walletBooks
        function onAdded() { pane.reset(); pane.finished() }
    }
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive) {
                pane.clearSecrets()
            }
        }
    }
    BookButton {
        Layout.fillWidth: true
        visible: pane.mode === "" && nativeWallet.open
        enabled: !walletBooks.busy && !nativeWallet.busy
        text: qsTr("Vygenerovat nová Boží slova")
        onClicked: pane.begin("random")
    }
    BookButton {
        Layout.fillWidth: true
        visible: pane.mode === ""
        enabled: !walletBooks.busy && !nativeWallet.busy
        text: qsTr("Použít vlastní slova")
        onClicked: pane.begin("personal")
    }
    BookButton {
        Layout.fillWidth: true
        visible: pane.mode === ""
        enabled: !walletBooks.busy && !nativeWallet.busy
        text: qsTr("Obnovit z vlastních slov a souboru")
        onClicked: pane.begin("backup")
    }
    BookButton {
        Layout.fillWidth: true
        visible: pane.mode === "" && nativeWallet.open
        enabled: !walletBooks.busy && !nativeWallet.busy
        text: qsTr("Použít jinou 25slovnou frázi")
        onClicked: pane.begin("seed")
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: pane.mode !== ""
        Line {
            text: pane.mode === "random" ? qsTr("Vznikne nová adresa s náhodnými 25 slovy. Předchozí adresu a její mince najdeš v Přehledu.")
                : pane.mode === "personal" ? qsTr("Zvol vlastní slova v libovolném jazyce. Vznikne nová adresa. Pro obnovu si uschovej svá slova a šifrovaný soubor .cathkeys.")
                : pane.mode === "backup" ? qsTr("Vyber šifrovaný soubor .cathkeys a zadej vlastní slova, která jsi při jeho uložení použil.")
                : qsTr("Zadej původních 25 slov ve stejném pořadí. Obnovená adresa se přidá do Přehledu.")
        }
        BookButton {
            Layout.fillWidth: true
            visible: pane.personal
            text: pane.mode === "backup" ? qsTr("Vybrat šifrovanou zálohu") : qsTr("Zvolit místo pro šifrovanou zálohu")
            onClicked: filePicker.open()
        }
        FileDialog {
            id: filePicker
            fileMode: pane.mode === "backup" ? FileDialog.OpenFile : FileDialog.SaveFile
            defaultSuffix: "cathkeys"
            nameFilters: [qsTr("Záloha peněženky (*.cathkeys)")]
            onAccepted: pane.chosenFile = selectedFile
        }
        Line { visible: pane.personal && pane.chosenFile.toString().length > 0; text: qsTr("Záložní soubor je vybraný.") }
        Secret { id: custom; visible: pane.mode !== "random"; placeholderText: pane.mode === "seed" ? qsTr("Původních 25 slov") : qsTr("Moje vlastní slova") }
        Secret { id: customAgain; visible: pane.mode === "personal"; placeholderText: qsTr("Zopakuj vlastní slova") }
        Secret { id: password; maximumLength: 256; placeholderText: nativeWallet.exists ? qsTr("Potvrď heslo peněženky") : qsTr("Nové heslo peněženky") }
        Secret { id: passwordAgain; visible: !nativeWallet.exists; maximumLength: 256; placeholderText: qsTr("Zopakuj nové heslo") }
        BookButton {
            Layout.fillWidth: true; primary: true
            text: pane.mode === "backup" || pane.mode === "seed" ? qsTr("Obnovit a vybrat peněženku") : qsTr("Vytvořit a vybrat novou peněženku")
            enabled: pane.mode !== "" && password.text.length > 0 && !walletBooks.busy && !nativeWallet.busy
                && (!pane.personal || pane.chosenFile.toString().length > 0) && (pane.mode === "random" || custom.text.length > 0)
            onClicked: {
                if ((!nativeWallet.exists && password.text !== passwordAgain.text) || (pane.mode === "personal" && custom.text !== customAgain.text)) {
                    pane.inputError = qsTr("Zadané údaje se při opakování neshodují.")
                    return
                }
                pane.inputError = ""
                walletBooks.add(pane.mode, password.text, custom.text, pane.chosenFile)
                password.clear(); passwordAgain.clear(); custom.clear(); customAgain.clear()
                Qt.inputMethod.hide()
            }
        }
        BookButton {
            Layout.fillWidth: true; enabled: !walletBooks.busy
            text: qsTr("Zpět"); onClicked: pane.reset()
        }
    }
    Line { visible: !!pane.inputError || !!walletBooks.status; text: pane.inputError || qsTranslate("Runtime", walletBooks.status) }
}
