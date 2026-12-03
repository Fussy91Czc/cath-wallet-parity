import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    spacing: 9
    component LabelText: Text {
        Layout.fillWidth: true
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        wrapMode: Text.Wrap; color: "#44362c"; font.pixelSize: 15
    }
    LabelText { text: qsTr("Algoritmus těžby"); font.bold: true }
    ComboBox {
        objectName: "miningAlgorithm"
        Layout.fillWidth: true
        model: ["SHA-256d", "Scrypt", "RandomX"]
        currentIndex: mining.algorithm
        Accessible.name: qsTr("Algoritmus těžby")
        onActivated: index => mining.algorithm = index
    }
    LabelText { text: qsTr("Pool hlavní sítě CATH · %1").arg(mining.endpoint) }
    LabelText { visible: !nativeWallet.open && !mining.active; text: qsTr("Pro zahájení těžby odemkni peněženku v Přehledu.") }
    LabelText { visible: mining.active && !nativeWallet.open; text: qsTr("Těžba běží se zamčenou peněženkou.") }
    LabelText { visible: nativeWallet.open || mining.active; text: qsTr("Výplatní adresa") }
    LabelText { visible: nativeWallet.open || mining.active; text: mining.active ? mining.payoutAddress : nativeWallet.address; wrapMode: Text.WrapAnywhere; font.pixelSize: 13 }
    RowLayout {
        Layout.fillWidth: true
        LabelText { text: qsTr("Režim těžby") }
        ComboBox {
            objectName: "miningMode"
            model: [qsTr("Společná těžba"), "SOLO"]
            currentIndex: mining.solo ? 1 : 0
            enabled: !mining.active
            Accessible.name: qsTr("Režim těžby")
            onActivated: index => mining.solo = index === 1
        }
    }
    LabelText { visible: mining.algorithm === 2 && mining.mobileProfiles; text: qsTr("Mobilní profil RandomX"); font.bold: true }
    ComboBox {
        objectName: "mobileRandomXProfile"
        visible: mining.algorithm === 2 && mining.mobileProfiles
        Layout.fillWidth: true
        model: [qsTr("Auto"), "Light + JIT", qsTr("Vyvážený · light + JIT"), "Fast · full + JIT", "Turbo · full + JIT"]
        currentIndex: mining.mobileProfile
        enabled: !mining.active
        onActivated: index => mining.mobileProfile = index
        Accessible.name: qsTr("Mobilní profil RandomX")
    }
    LabelText {
        visible: mining.algorithm === 2 && mining.mobileProfiles
        text: qsTr("Auto: light, nejvýše 2 vlákna a 35 %. Light: nejvýše 35 %. Vyvážený: nejvýše 60 %. Fast: celý dataset, nejvýše 60 %. Turbo: celý dataset s tebou zvoleným limitem. Nižší vlastní limit platí vždy.")
    }
    LabelText {
        visible: mining.algorithm === 2 && mining.mobileProfiles
        text: qsTr("Celý dataset potřebuje přibližně 2080 MiB plus 256 MiB cache, paměť vláken a rezervu systému. Při nedostatku paměti se použije light režim. JIT se zapne jen tam, kde ho zařízení podporuje.")
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText { text: qsTr("Vlákna CPU") }
        SpinBox {
            objectName: "miningThreads"; from: 1; to: mining.maxThreads
            value: mining.threads; enabled: !mining.active
            Accessible.name: qsTr("Vlákna CPU")
            onValueModified: mining.threads = value
        }
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText { text: qsTr("Vytížení na vlákno (%)") }
        SpinBox {
            from: 10; to: 100; stepSize: 10
            value: mining.limit; enabled: !mining.active
            Accessible.name: qsTr("Vytížení na vlákno (%)")
            onValueModified: mining.limit = value
        }
    }
    BookButton {
        objectName: "miningAction"
        Layout.fillWidth: true; primary: true
        text: mining.active ? qsTr("Zastavit těžbu") : qsTr("Spustit těžbu")
        enabled: mining.active || nativeWallet.open
        onClicked: mining.active ? mining.stop() : mining.start(nativeWallet.address)
    }
    LabelText { text: qsTranslate("Runtime",mining.status); visible: mining.status.length > 0 }
    ProgressBar { Layout.fillWidth: true; visible: mining.preparing; from: 0; to: 100; value: mining.preparationPercent; indeterminate: mining.preparationPercent === 0 }
    LabelText { visible: mining.preparing; text: qsTr("Příprava RandomX · %1 % · lze zastavit").arg(mining.preparationPercent) }
    LabelText {
        visible: mining.algorithm === 2 && mining.mobileProfiles && mining.memoryMode.length > 0
        text: qsTr("Skutečný režim: %1 · %2 · %3 vláken · limit %4 %").arg(mining.memoryMode).arg(mining.jitActive ? "JIT" : qsTr("interpret")).arg(mining.effectiveThreads).arg(mining.effectiveDuty)
    }
    LabelText {
        visible: mining.mobileProfiles
        text: mining.thermalStatus < 0 ? qsTr("Teplotní stav zařízení není dostupný.") : qsTr("Teplotní stav Android: %1 / 6").arg(mining.thermalStatus)
    }
    LabelText { visible: mining.mobileProfiles && mining.safetyDetail.length > 0; text: mining.safetyDetail.split("\n").map(line => qsTranslate("Runtime", line)).join("\n") }

    LabelText { text: qsTr("Výkon · %1 H/s").arg(Number(mining.rate).toLocaleString(Qt.locale(preferences.language), "f", 1)); font.bold: true }
    LabelText { text: qsTr("Přijaté podíly · %1").arg(mining.accepted) }
    LabelText { text: qsTr("Odmítnuté podíly · %1").arg(mining.rejected) }
    LabelText { text: qsTr("Hlášky těžaře"); font.bold: true }
    LabelText { visible: mining.events.length === 0; text: qsTr("Po spuštění se zde zobrazí odpovědi poolu.") }
    Repeater {
        model: mining.events
        delegate: LabelText {
            required property var modelData
            textFormat: Text.PlainText
            text: modelData.time + "  " + qsTranslate("Runtime",modelData.message)
                  + (modelData.detail ? " · " + qsTranslate("Runtime",modelData.detail) : "")
        }
    }
}
