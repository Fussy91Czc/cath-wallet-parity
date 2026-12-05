import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    signal adsRequested()
    signal nodeRequested()
    signal protectionRequested()
    spacing: 12
    BookButton {
        objectName: "openPostQuantumProtection"
        Layout.fillWidth: true
        text: qsTr("Postkvantová ochrana")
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
