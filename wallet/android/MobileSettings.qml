import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: pane
    visible: mobile.android
    spacing: 8
    component LabelText: Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#49392f" }
    component Password: BookField {
        Layout.fillWidth: true
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        maximumLength: 256
    }
    LabelText { text: qsTr("Oznámení a zvuky"); font.bold: true }
    Switch { text: qsTr("Upozornit na příchozí platbu"); checked: mobile.alerts; onToggled: mobile.alerts = checked }
    Switch { text: qsTr("Zvuk oznámení"); enabled: mobile.alerts; checked: mobile.sound; onToggled: mobile.sound = checked }
    BookButton { Layout.fillWidth: true; text: qsTr("Vybrat vlastní zvuk"); enabled: mobile.alerts && mobile.sound; onClicked: mobile.chooseSound() }
    LabelText {
        visible: mobile.alerts && mobile.sound
        text: mobile.customSound ? qsTr("Vybraný zvuk: vlastní soubor")
             : mobile.bundledSound ? qsTr("Vybraný zvuk: CATH") : qsTr("Vybraný zvuk: systémový")
    }
    BookButton { Layout.fillWidth: true; visible: mobile.sound && mobile.alerts && !mobile.bundledSound; text: qsTr("Použít zvuk CATH"); onClicked: mobile.useBuiltInSound(true) }
    BookButton { Layout.fillWidth: true; visible: mobile.sound && mobile.alerts && (mobile.customSound || mobile.bundledSound); text: qsTr("Obnovit systémový zvuk"); onClicked: mobile.useBuiltInSound(false) }
    BookButton {
        Layout.fillWidth: true; visible: mobile.alerts
        text: mobile.notificationsAllowed ? qsTr("Vyzkoušet oznámení") : qsTr("Povolit oznámení v Androidu")
        onClicked: { if (mobile.notificationsAllowed) mobile.testNotification(); else mobile.notificationSettings() }
    }
    LabelText { text: qsTr("Zabezpečení peněženky"); font.bold: true }
    LabelText {
        visible: !mobile.enrolled && (!nativeWallet.exists || mobile.biometricState !== 0)
        text: !nativeWallet.exists ? qsTr("Nejdřív vytvoř nebo obnov peněženku.")
              : mobile.biometricState === 11 ? qsTr("V Androidu nejdřív zaregistruj otisk nebo jinou silnou biometrii.")
              : mobile.biometricState === 12 ? qsTr("Telefon neposkytuje silnou biometrii pro odemčení peněženky.")
              : qsTr("Biometrie je dočasně nedostupná. Zkontroluj zabezpečení telefonu.")
    }
    BookButton {
        Layout.fillWidth: true; visible: nativeWallet.exists && !mobile.enrolled && mobile.biometricState !== 0
        text: qsTr("Otevřít zabezpečení telefonu")
        onClicked: mobile.openBioSettings()
    }
    property string action: ""
    property string issue: ""
    function reset() { action = ""; issue = ""; secret.clear(); again.clear(); pass.clear(); repeatPass.clear() }
    onVisibleChanged: if (!visible && pass && mobile) { reset(); mobile.cancelBioSetup() }
    Connections { target: walletBooks; function onSwitching() { pane.reset() } }
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationHidden || Qt.application.state === Qt.ApplicationSuspended) pane.reset() } }
    BookButton {
        Layout.fillWidth: true; visible: nativeWallet.exists && (mobile.biometricState === 0 || mobile.enrolled)
        text: mobile.enrolled ? qsTr("Vypnout biometrický zámek") : qsTr("Zapnout biometrický zámek")
        onClicked: { pane.reset(); pane.action = "bio" }
    }
    LabelText { visible: pane.action !== "bio" && mobile.nfc; text: qsTr("Šifrovaná NFC záloha"); font.bold: true }
    LabelText { visible: pane.action !== "bio" && mobile.nfc; text: qsTr("K obnově na jiném telefonu potřebuješ kartu a její samostatné heslo. Pro zápis použij prázdnou NDEF kartu.") }
    BookButton {
        Layout.fillWidth: true; visible: pane.action !== "bio" && mobile.nfc && nativeWallet.open; text: qsTr("Zálohovat 25 slov na NFC kartu")
        onClicked: { pane.reset(); pane.action = "write" }
    }
    BookButton {
        Layout.fillWidth: true; visible: pane.action !== "bio" && mobile.nfc && (nativeWallet.open || !nativeWallet.exists); text: qsTr("Obnovit peněženku z NFC karty")
        onClicked: { pane.reset(); pane.action = "read" }
    }
    ColumnLayout {
        visible: pane.action !== ""; Layout.fillWidth: true
        Password { id: pass; Accessible.name: placeholderText; placeholderText: nativeWallet.exists ? qsTr("Heslo peněženky") : qsTr("Nové heslo peněženky") }
        Password { id: repeatPass; visible: !nativeWallet.exists && pane.action === "read"; placeholderText: qsTr("Zopakuj nové heslo") }
        Password { id: secret; visible: pane.action !== "bio"; placeholderText: qsTr("Heslo ke kartě (alespoň 12 znaků)") }
        Password { id: again; visible: pane.action === "write"; placeholderText: qsTr("Zopakuj heslo ke kartě") }
        BookButton {
            Layout.fillWidth: true; text: qsTr("Pokračovat"); enabled: pass.text.length > 0 && !walletBooks.busy && (!nativeWallet.busy || (pane.action === "bio" && nativeWallet.open))
            onClicked: {
                if ((pane.action === "write" && secret.text !== again.text) || (repeatPass.visible && pass.text !== repeatPass.text)) {
                    pane.issue = qsTr("Zadaná hesla se neshodují."); return
                }
                if (pane.action === "bio") { if (mobile.enrolled) mobile.disableBio(pass.text); else mobile.enableBio(pass.text) }
                else if (pane.action === "write") mobile.writeCard(pass.text,secret.text)
                else mobile.readCard(pass.text,secret.text)
                pane.reset()
            }
        }
        BookButton { Layout.fillWidth: true; text: qsTr("Zrušit"); onClicked: pane.reset() }
    }
    LabelText { visible: text.length > 0; text: pane.issue || mobile.status || walletBooks.status }
}
