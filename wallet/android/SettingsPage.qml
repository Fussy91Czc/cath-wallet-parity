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
