import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    spacing: 12
    Text {
        Layout.fillWidth: true
        text: cathNodeHost.bundledNode
            ? qsTr("ARM64 uzel je součástí tohoto APK. Před spuštěním se ověřuje jeho kontrolní součet a identita sítě. Aktualizuje se společně s aplikací.")
            : qsTr("Peněženka může provozovat vlastní ověřený uzel. Stažení probíhá z GitHubu a před spuštěním se kontroluje podpis vydavatele i obsah balíku.")
        color: "#564538"; wrapMode: Text.Wrap
    }
    Text {
        visible: !cathNodeHost.supported
        Layout.fillWidth: true
        text: qsTr("Pro tento systém zatím není podepsaný balík CATH uzlu. Tato peněženka může dál používat dostupné vzdálené uzly.")
        color: "#68291f"; wrapMode: Text.Wrap
    }
    Text {
        objectName: "localNodeStatus"
        Layout.fillWidth: true
        text: cathNodeHost.status
        color: cathNodeHost.ready ? "#326947" : "#564538"
        wrapMode: Text.Wrap; font.bold: true
    }
    Text {
        Layout.fillWidth: true
        visible: cathNodeHost.version.length > 0
        text: qsTr("Verze uzlu %1").arg(cathNodeHost.version)
        color: "#564538"
    }
    Text {
        Layout.fillWidth: true
        visible: cathNodeHost.running
        text: qsTr("Bloky: %1 / %2 · dostupné uzly: %3")
            .arg(cathNodeHost.height).arg(cathNodeHost.targetHeight || "…").arg(cathNodeHost.peerCount)
        color: "#30221b"; wrapMode: Text.Wrap
    }
    LocalExplorerPage { Layout.fillWidth: true }
    ProgressBar {
        Layout.fillWidth: true
        visible: cathNodeHost.busy
        from: 0; to: 100; value: cathNodeHost.progress
        indeterminate: cathNodeHost.progress === 0 || cathNodeHost.progress === 100
    }
    BookButton {
        objectName: "installOwnNode"
        Layout.fillWidth: true
        visible: cathNodeHost.supported && !cathNodeHost.running
        enabled: !cathNodeHost.busy
        text: cathNodeHost.bundledNode ? qsTr("Ověřit a spustit vestavěný uzel")
            : cathNodeHost.installed ? qsTr("Ověřit nové vydání a spustit uzel") : qsTr("Stáhnout a spustit vlastní uzel")
        onClicked: {
            cathNodeHost.installAndStart()
            if (desktopStartup.supported) desktopStartup.enabled = true
        }
    }
    BookButton {
        Layout.fillWidth: true
        visible: !cathNodeHost.bundledNode && cathNodeHost.supported && cathNodeHost.installed && !cathNodeHost.running
        enabled: !cathNodeHost.busy
        text: qsTr("Spustit už nainstalovaný uzel")
        onClicked: cathNodeHost.start()
    }
    BookButton {
        objectName: "stopOwnNode"
        Layout.fillWidth: true
        visible: cathNodeHost.running || cathNodeHost.busy || cathNodeHost.autoStart
        text: qsTr("Zastavit uzel a vypnout jeho automatický start")
        onClicked: cathNodeHost.stop()
    }
    Switch {
        objectName: "ownNodeAtWalletStart"
        Layout.fillWidth: true
        visible: cathNodeHost.supported
        text: qsTr("Spouštět vlastní uzel s peněženkou")
        checked: cathNodeHost.autoStart
        onToggled: cathNodeHost.autoStart = checked
    }
    Switch {
        objectName: "keepCathSyncInBackground"
        Layout.fillWidth: true
        visible: mobile.android
        text: qsTr("Udržovat synchronizaci CATH na pozadí")
        checked: mobile.backgroundSyncEnabled
        onToggled: mobile.backgroundSyncEnabled = checked
    }
    Text {
        Layout.fillWidth: true
        visible: mobile.android
        text: mobile.backgroundSyncUnavailable
            ? qsTr("Android službu nepovolil nebo ji ukončil. Až je aplikace otevřená, vypni a znovu zapni synchronizaci na pozadí.")
            : mobile.backgroundSyncRunning
              ? qsTr("Synchronizace na pozadí běží. V oznámení ji lze zastavit.")
              : qsTr("Po zapnutí může otevřená peněženka nebo vlastní uzel dál sledovat nové bloky, i když se obrazovka peněženky zamkne. Android může běh omezit.")
        wrapMode: Text.Wrap
        color: "#564538"
    }
    Switch {
        Layout.fillWidth: true
        visible: desktopStartup.supported && cathNodeHost.supported
        text: qsTr("Spouštět peněženku se systémem")
        checked: desktopStartup.enabled
        onToggled: desktopStartup.enabled = checked
    }
    Text {
        Layout.fillWidth: true
        visible: text.length > 0
        text: cathNodeHost.error || desktopStartup.error
        color: "#68291f"; wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        text: qsTr("Ostatní CATH uzly")
        color: "#30221b"; font.bold: true
    }
    Text {
        Layout.fillWidth: true
        text: qsTr("Ulož známé veřejné CATH peer adresy, každou na samostatný řádek. Pro spojení při výpadku Lajkto přidej také uzel provozovaný na jiném serveru. Úplná kola blockchainu vždy ověřuje místní uzel.")
        color: "#564538"; wrapMode: Text.Wrap
    }
    ScrollView {
        id: peerScroll
        Layout.fillWidth: true
        Layout.preferredHeight: 130
        contentWidth: availableWidth; clip: true
        TextArea {
            id: addresses
            objectName: "ownNodePeers"
            width: peerScroll.availableWidth
            text: cathNodeHost.peersText
            wrapMode: TextEdit.WrapAnywhere
            selectByMouse: true
            color: "#30221b"
            background: Rectangle { color: "#fff9ec"; border.color: "#cfbc98"; radius: 6 }
        }
    }
    Switch {
        id: sharePeer
        objectName: "shareOwnNode"
        Layout.fillWidth: true
        enabled: cathNodeHost.supported
        text: qsTr("Nabízet veřejná data uzlu ostatním")
        checked: cathNodeHost.shareEnabled
    }
    BookField {
        id: port
        objectName: "ownNodePeerPort"
        Layout.fillWidth: true
        text: String(cathNodeHost.listenPort)
        placeholderText: qsTr("Port veřejného peer spojení")
        inputMethodHints: Qt.ImhDigitsOnly
        validator: IntValidator { bottom: 1024; top: 65535 }
    }
    Text {
        Layout.fillWidth: true
        visible: sharePeer.checked
        text: qsTr("Sdílí se veřejný blockchain a ověřené transakce. Soukromé RPC peněženky zůstává pouze na tomto zařízení. Pro příchozí spojení z internetu může být potřeba povolit zvolený port v routeru.")
        color: "#564538"; wrapMode: Text.Wrap
    }
    Text {
        objectName: "ownNodeSharingStatus"
        Layout.fillWidth: true
        visible: cathNodeHost.sharingStatus.length > 0
        text: cathNodeHost.sharingStatus
        color: cathNodeHost.shareEnabled && cathNodeHost.activeListenPort === 0 ? "#68291f" : "#564538"
        wrapMode: Text.Wrap
    }
    BookButton {
        Layout.fillWidth: true
        text: qsTr("Uložit síť uzlů")
        onClicked: cathNodeHost.configurePeers(addresses.text, Number(port.text), sharePeer.checked)
    }
}
