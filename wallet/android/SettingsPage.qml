import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: settingsPage
    signal adsRequested()
    signal nodeRequested()
    signal protectionRequested()
    signal backupRequested()
    spacing: 12
    PostQuantumBadge {}
    Text {
        Layout.fillWidth: true
        visible: pqSetup.newWalletPending
        wrapMode: Text.Wrap
        color: "#68291f"
        text: qsTr("Dokonči zálohu nové peněženky. Nevytvářej další klíč, pokud už je záloha uložená.")
    }
    BookButton {
        objectName: "openPostQuantumProtection"
        Layout.fillWidth: true
        text: qsTr("Zabezpečit")
        Accessible.name: text
        onClicked: protectionRequested()
    }
    CheckBox {
        objectName: "postQuantumReminder"
        Layout.fillWidth: true
        text: qsTr("Připomínat při otevření peněženky")
        Accessible.name: text
        checked: preferences.showProtectionReminder
        onToggled: preferences.showProtectionReminder = checked
    }
    PostQuantumVisibility {
        Layout.fillWidth: true
        walletAddress: nativeWallet.open && !mobile.locked ? nativeWallet.address : ""
        preferenceStore: preferences
    }
    Loader {
        Layout.fillWidth: true
        active: pqMigration !== null
        sourceComponent: Component {
            PostQuantumMigration {
                controller: pqMigration
                nodeHost: cathNodeHost
                onBackupRequested: settingsPage.backupRequested()
                onNodeRequested: settingsPage.nodeRequested()
            }
        }
    }
    Text {
        text: qsTr("Aktualizace peněženky")
        color: "#30221b"
        font.bold: true
    }
    Text {
        objectName: "installedWalletVersion"
        text: qsTr("Nainstalovaná verze %1").arg(Qt.application.version)
        color: "#30221b"
    }
    Switch {
        objectName: "automaticWalletUpdates"
        Layout.fillWidth: true
        text: walletUpdates.inAppInstallSupported
            ? qsTr("Automaticky hledat a stahovat aktualizace")
            : qsTr("Automaticky hledat aktualizace")
        Layout.maximumWidth: parent.width
        checked: walletUpdates.automatic
        onToggled: walletUpdates.automatic = checked
    }
    BookButton {
        Layout.fillWidth: true
        text: qsTr("Zkontrolovat aktualizace")
        enabled: !walletUpdates.checking && !walletUpdates.downloading
        onClicked: walletUpdates.checkNow()
    }
    Text {
        Layout.fillWidth: true
        visible: text.length > 0
        color: "#564538"
        wrapMode: Text.Wrap
        text: walletUpdates.status.length > 0 ? walletUpdates.status
              : walletUpdates.availableVersion.length > 0
                ? qsTr("Je dostupná verze %1.").arg(walletUpdates.availableVersion) : ""
    }
    BookButton {
        Layout.fillWidth: true
        visible: walletUpdates.availableVersion.length > 0
        text: qsTr("Otevřít oficiální stažení")
        onClicked: walletUpdates.openDownload()
    }
    BookButton {
        Layout.fillWidth: true
        visible: walletUpdates.inAppInstallSupported && walletUpdates.availableVersion.length > 0
        enabled: !walletUpdates.checking && !walletUpdates.downloading
        text: walletUpdates.updateReady ? qsTr("Nainstalovat ověřenou aktualizaci")
                                       : qsTr("Stáhnout ověřenou aktualizaci")
        onClicked: {
            if (walletUpdates.updateReady)
                walletUpdates.installUpdate()
            else
                walletUpdates.downloadUpdate()
        }
    }
    Switch {
        objectName: "walletStartAtLogin"
        visible: desktopStartup.supported
        Layout.fillWidth: true
        text: qsTr("Spustit peněženku se systémem")
        checked: desktopStartup.enabled
        onToggled: desktopStartup.enabled = checked
    }
    Text {
        Layout.fillWidth: true
        visible: text.length > 0
        text: desktopStartup.error
        wrapMode: Text.Wrap
        color: "#68291f"
    }
    Switch {
        objectName: "mineAtWalletStart"
        Layout.fillWidth: true
        text: qsTr("Spustit těžbu po startu peněženky")
        checked: mining.mineOnStartup
        onToggled: mining.mineOnStartup = checked
    }
    Text {
        Layout.fillWidth: true
        visible: mining.mineOnStartup
        color: "#564538"
        wrapMode: Text.Wrap
        text: mining.startupAddress.length
            ? qsTr("Těžba se spustí i se zamčenou peněženkou. Použije uloženou veřejnou adresu.")
            : qsTr("Odemkni peněženku jednou, aby se uložila její veřejná adresa pro těžbu.")
    }
    MobileSettings { Layout.fillWidth: true }
    Loader {
        Layout.fillWidth: true
        active: mobile.android && chainSnapshot !== null
        sourceComponent: Component {
            ColumnLayout {
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.bold: true
                    color: "#30221b"
                    text: qsTr("Experimentální: kopie řetězce CATH")
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: "#564538"
                    text: qsTr("Pouze ověřená data uzlu, bez klíčů, peněženky a čekajících plateb. Vybraný import se jen ověří a uloží odděleně. Nepřepíše běžící uzel.")
                }
                BookButton {
                    objectName: "exportCathChainSnapshot"
                    Layout.fillWidth: true
                    text: qsTr("Exportovat řetězec CATH")
                    enabled: !chainSnapshot.busy && cathNodeHost.ready
                    onClicked: saveChain.open()
                }
                BookButton {
                    objectName: "stageCathChainSnapshot"
                    Layout.fillWidth: true
                    text: qsTr("Připravit import řetězce")
                    enabled: !chainSnapshot.busy && !chainSnapshot.staged
                    onClicked: confirmChainStage.open()
                }
                BookButton {
                    objectName: "discardCathChainSnapshot"
                    Layout.fillWidth: true
                    visible: chainSnapshot.staged
                    text: qsTr("Smazat odloženou kopii")
                    enabled: !chainSnapshot.busy
                    onClicked: confirmChainDelete.open()
                }
                Text {
                    Layout.fillWidth: true
                    visible: chainSnapshot.status.length > 0
                    wrapMode: Text.Wrap
                    color: "#564538"
                    text: chainSnapshot.status
                }
                FileDialog {
                    id: saveChain
                    title: qsTr("Uložit novou kopii řetězce")
                    fileMode: FileDialog.SaveFile
                    nameFilters: [qsTr("CATH snapshot (*.cathchain)")]
                    defaultSuffix: "cathchain"
                    onAccepted: chainSnapshot.exportDocument(selectedFile)
                }
                FileDialog {
                    id: openChain
                    title: qsTr("Vybrat kopii řetězce CATH")
                    fileMode: FileDialog.OpenFile
                    nameFilters: [qsTr("CATH snapshot (*.cathchain)"), qsTr("Všechny soubory (*)")]
                    onAccepted: chainSnapshot.stageDocument(selectedFile)
                }
                Dialog {
                    id: confirmChainStage
                    title: qsTr("Připravit import řetězce?")
                    modal: true
                    standardButtons: Dialog.Ok | Dialog.Cancel
                    onAccepted: openChain.open()
                }
                Dialog {
                    id: confirmChainDelete
                    title: qsTr("Smazat jen odloženou kopii?")
                    modal: true
                    standardButtons: Dialog.Ok | Dialog.Cancel
                    onAccepted: chainSnapshot.discardStaged()
                }
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !mobile.android
        Text { text: qsTr("Oznámení a zvuky"); font.bold: true; color: "#30221b" }
        Switch { Layout.fillWidth: true; text: qsTr("Upozornit na příchozí platbu"); checked: mobile.alerts; onToggled: mobile.alerts = checked }
        Switch { Layout.fillWidth: true; text: qsTr("Zvuk oznámení"); enabled: mobile.alerts; checked: mobile.sound; onToggled: mobile.sound = checked }
        BookButton { Layout.fillWidth: true; text: qsTr("Vybrat vlastní zvuk"); enabled: mobile.alerts && mobile.sound; onClicked: desktopSoundFile.open() }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#564538"; visible: mobile.alerts && mobile.sound
            text: mobile.customSound ? qsTr("Vybraný zvuk: vlastní soubor") : qsTr("Vybraný zvuk: CATH") }
        BookButton { Layout.fillWidth: true; text: qsTr("Použít zvuk CATH"); visible: mobile.customSound; onClicked: mobile.useBuiltInSound(true) }
        BookButton { Layout.fillWidth: true; text: qsTr("Vyzkoušet oznámení"); enabled: mobile.alerts; onClicked: mobile.testNotification() }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#564538"; text: qsTr("Oznámení jsou zobrazena v otevřené desktopové aplikaci. Po ukončení peněženky nejsou doručována.") }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; visible: !!mobile.status; text: mobile.status; color: "#68291f" }
        FileDialog {
            id: desktopSoundFile; title: qsTr("Vybrat vlastní zvuk")
            nameFilters: [qsTr("Zvuk (*.wav *.mp3 *.ogg *.flac *.m4a)")]
            onAccepted: mobile.setDesktopSound(selectedFile)
        }
    }
    Switch {
        objectName: "automaticPaymentVoice"
        Layout.fillWidth: true
        text: qsTr("Automaticky přehrát zvuk nové platby")
        checked: nativeWallet.autoVoice
        onToggled: nativeWallet.autoVoice = checked
    }
    BookButton {
        objectName: "openNodeSettings"
        Layout.fillWidth: true
        text: qsTr("Vlastní CATH uzel")
        onClicked: nodeRequested()
    }
    BookButton {
        objectName: "openAdsSettings"
        Layout.fillWidth: true
        text: qsTr("Reklamy")
        onClicked: adsRequested()
    }
    Text {
        text: qsTr("Jazyk")
        color: "#30221b"; font.bold: true
    }
    LanguageSwitch { Layout.fillWidth: true }
    Switch {
        id: capture
        visible: Qt.platform.os === "android"
        Layout.fillWidth: true
        text: qsTr("Povolit snímky obrazovky")
        checked: preferences.screenshots
        onToggled: preferences.screenshots = checked
        Accessible.name: text
    }
}
