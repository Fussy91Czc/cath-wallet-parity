import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    spacing: 12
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
        text: qsTr("Automaticky hledat aktualizace")
        checked: walletUpdates.automatic
        onToggled: walletUpdates.automatic = checked
    }
    BookButton {
        Layout.fillWidth: true
        text: qsTr("Zkontrolovat aktualizace")
        enabled: !walletUpdates.checking
        onClicked: walletUpdates.checkNow()
    }
    Text {
        Layout.fillWidth: true
        visible: text.length > 0
        color: "#564538"
        wrapMode: Text.Wrap
        text: walletUpdates.availableVersion
              ? qsTr("Je dostupná verze %1.").arg(walletUpdates.availableVersion)
              : walletUpdates.status
    }
    BookButton {
        Layout.fillWidth: true
        visible: walletUpdates.availableVersion.length > 0
        text: qsTr("Otevřít oficiální stažení")
        onClicked: walletUpdates.openDownload()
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
