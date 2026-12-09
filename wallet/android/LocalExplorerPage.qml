import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: view
    property bool opened: false
    readonly property var record: localExplorer.result
    spacing: 9

    BookButton {
        objectName: "openLocalExplorer"
        Layout.fillWidth: true
        text: view.opened ? qsTr("Zavřít lokální explorer") : qsTr("Lokální blockchain explorer")
        onClicked: {
            view.opened = !view.opened
            if (!view.opened) localExplorer.clear()
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 9
        visible: view.opened
        Text {
            Layout.fillWidth: true
            color: "#564538"
            wrapMode: Text.Wrap
            text: qsTr("Hledá pouze ve vlastním uzlu v tomto zařízení. Nepoužívá web ani vzdálené uzly.")
        }
        Text {
            Layout.fillWidth: true
            color: "#68291f"
            wrapMode: Text.Wrap
            visible: !localExplorer.available || !cathNodeHost.ready
            text: localExplorer.available
                ? qsTr("Výsledky jsou jen z dosud stažených bloků a nemusí být aktuální.")
                : qsTr("Nejdřív spusť vlastní CATH uzel a počkej na ověření sítě.")
        }
        BookButton {
            objectName: "localExplorerLatest"
            Layout.fillWidth: true
            text: qsTr("Poslední místní blok")
            enabled: localExplorer.available && !localExplorer.busy
            onClicked: localExplorer.latest()
        }
        ComboBox {
            id: kind
            objectName: "localExplorerType"
            Layout.fillWidth: true
            model: [qsTr("Výška bloku"), qsTr("Hash bloku"), qsTr("ID transakce")]
        }
        BookField {
            id: term
            objectName: "localExplorerQuery"
            Layout.fillWidth: true
            maximumLength: 64
            placeholderText: kind.currentText
            inputMethodHints: kind.currentIndex === 0 ? Qt.ImhDigitsOnly : Qt.ImhNoPredictiveText
            onAccepted: search.clicked()
        }
        BookButton {
            id: search
            objectName: "localExplorerSearch"
            Layout.fillWidth: true
            text: qsTr("Najít v místním uzlu")
            enabled: term.text.length > 0 && localExplorer.available && !localExplorer.busy
            onClicked: {
                if (!enabled) return
                if (kind.currentIndex === 0) localExplorer.findHeight(term.text)
                else if (kind.currentIndex === 1) localExplorer.findBlock(term.text)
                else localExplorer.findTransaction(term.text)
            }
        }
        Text {
            Layout.fillWidth: true
            color: "#68291f"
            wrapMode: Text.Wrap
            visible: text.length > 0
            text: localExplorer.busy ? qsTr("Hledám v místním uzlu…") : localExplorer.error
        }
        Text {
            objectName: "localExplorerResult"
            Layout.fillWidth: true
            visible: !!view.record.type
            color: "#30221b"
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            text: {
                const r = view.record
                if (r.type === "block") {
                    const date = new Date(Number(r.timestamp) * 1000)
                    const stamp = Number(r.timestamp) === 0 ? "" : ("\n" + Qt.formatDateTime(date, "yyyy-MM-dd hh:mm:ss"))
                    return qsTr("Blok %1 · transakcí: %2").arg(r.height).arg(r.transactionCount)
                        + stamp + "\n" + r.hash + (r.orphan ? "\n" + qsTr("Mimo hlavní větev") : "")
                }
                if (r.type === "transaction")
                    return (r.pending ? qsTr("Čeká v místním mempoolu") : qsTr("Potvrzeno v bloku %1").arg(r.height)) + "\n" + r.hash
                return ""
            }
        }
    }

    Component.onDestruction: if (localExplorer) localExplorer.clear()
}
