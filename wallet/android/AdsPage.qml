import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    spacing: 11

    component Line: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: "#30221b"
    }

    Switch {
        objectName: "receiveCathAds"
        Layout.fillWidth: true
        text: qsTr("Přijímat reklamy")
        checked: walletAds.enabled
        onToggled: walletAds.enabled = checked
    }
    Switch {
        objectName: "showCathAdsWhileLocked"
        Layout.fillWidth: true
        enabled: walletAds.enabled
        text: qsTr("Zobrazovat i při zamčené peněžence")
        checked: walletAds.whileLocked
        onToggled: walletAds.whileLocked = checked
    }

    ColumnLayout {
        Layout.fillWidth: true
        enabled: walletAds.enabled

        Line { text: qsTr("Minimální nabízená odměna za reklamu v CATH") }
        BookField {
            id: reward
            Layout.fillWidth: true
            Accessible.name: qsTr("Minimální odměna v CATH")
            maximumLength: 30
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            text: walletAds.minimum
        }
        Line { text: qsTr("Maximum reklam za 24 hodin") }
        SpinBox { id: limit; from: 1; to: 24; value: walletAds.dailyLimit }
        Line { text: qsTr("Dobrovolné cílení podle země a regionu") }
        BookField {
            id: country
            Layout.fillWidth: true
            placeholderText: qsTr("Kód země, např. CZ")
            maximumLength: 2
            text: walletAds.country
        }
        BookField {
            id: region
            Layout.fillWidth: true
            placeholderText: qsTr("Region")
            maximumLength: 48
            text: walletAds.region
        }
        BookButton {
            Layout.fillWidth: true
            primary: true
            text: qsTr("Uložit nabídku")
            onClicked: walletAds.save(reward.text, limit.value, country.text, region.text)
        }
        BookButton {
            Layout.fillWidth: true
            enabled: !walletAds.loading && (nativeWallet.open || walletAds.whileLocked)
            text: walletAds.loading ? qsTr("Hledám kampaně…") : qsTr("Vyhledat schválenou kampaň")
            onClicked: walletAds.refresh()
        }
    }
    Line { visible: !!walletAds.status; text: walletAds.status }
    Line {
        visible: walletAds.enabled
        text: qsTr("Katalog ukazuje nabídky kampaní. Výplaty odměn CATH zatím nejsou aktivní.")
    }
}
