import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: overview
    objectName: "balanceOverview"
    spacing: 9
    property string language: "cs"
    property string currentTotal: ""
    property string currentOrdinary: ""
    property string currentProtected: ""
    property string previousTotal: ""
    property string previousOrdinary: ""
    property string previousProtected: ""
    property string ordinaryFallback: ""
    property string protectedFallback: ""
    property string historicalProtected: ""
    property string sendable: ""
    property bool protectionConfirmed: false
    property bool migrationPending: false
    property string syncText: ""
    property bool syncInProgress: false
    property real syncRatio: 0
    signal detailsRequested()

    // All values are strings, never JS doubles. A cached sum must use the
    // two components of the same historical pair, not newer individual values.
    readonly property bool currentPair: currentTotal.length > 0 && currentOrdinary.length > 0 && currentProtected.length > 0
    readonly property bool previousPair: !currentPair && previousTotal.length > 0 && previousOrdinary.length > 0 && previousProtected.length > 0
    readonly property string totalValue: currentPair ? currentTotal : previousPair ? previousTotal : ""
    readonly property string ordinaryValue: currentPair ? currentOrdinary : previousPair ? previousOrdinary : ordinaryFallback
    readonly property string protectedValue: currentPair ? currentProtected : previousPair ? previousProtected : protectedFallback || historicalProtected
    function formatAmount(value) {
        if (!value) return "—"
        const canonical = value.replace(/[ \u00a0\u202f]/g, "").replace(",", ".")
        if (!/^\d+(?:\.\d{1,8})?$/.test(canonical)) return value
        const parts = canonical.split(".")
        const integer = parts[0].replace(/\B(?=(\d{3})+(?!\d))/g, " ")
        const fraction = (parts[1] || "").replace(/0+$/, "")
        return integer + (fraction ? (language === "en" ? "." : ",") + fraction : "")
    }
    component AmountText: Text {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        textFormat: Text.PlainText
        wrapMode: Text.NoWrap
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 13
        color: "#68291f"
        font.pixelSize: 20
        font.bold: true
    }
    component CaptionText: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.pixelSize: 13
        color: "#655444"
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: totalContent.implicitHeight + 24
        radius: 7
        color: "#f1e4c9"
        border.color: "#cdb88e"
        ColumnLayout {
            id: totalContent
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            CaptionText { text: qsTr("Celkem v peněžence"); font.bold: true }
            AmountText {
                objectName: "combinedBalanceLine"
                font.pixelSize: 28
                text: overview.formatAmount(overview.totalValue) + (overview.totalValue ? " CATH" : "")
            }
            CaptionText {
                objectName: "balanceFreshness"
                visible: !overview.currentPair
                text: overview.previousPair ? qsTr("Naposledy ověřeno · aktualizuji…") : qsTr("Ověřuje se…")
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        CaptionText { text: qsTr("Běžný zůstatek") }
        AmountText { objectName: "classicBalanceLine"; text: overview.formatAmount(overview.ordinaryValue) + (overview.ordinaryValue ? " CATH" : "") }
        CaptionText {
            objectName: "classicSendableLine"
            visible: overview.currentPair && overview.sendable.length > 0
            text: qsTr("Běžné k odeslání: %1 CATH").arg(overview.formatAmount(overview.sendable))
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Image {
            objectName: "pqProtectionShield"
            Layout.preferredWidth: 29
            Layout.preferredHeight: 29
            source: overview.protectionConfirmed && !overview.previousPair ? "qrc:/pq-brand/pq-shield-confirmed.png" : "qrc:/pq-brand/pq-shield-inactive.png"
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: false
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            CaptionText { text: qsTr("Zabezpečené (PQ)") }
            AmountText {
                objectName: "protectedBalanceLine"
                color: overview.protectionConfirmed && !overview.previousPair ? "#27583f" : "#68291f"
                text: overview.formatAmount(overview.protectedValue) + (overview.protectedValue ? " CATH" : "")
            }
            CaptionText {
                objectName: "protectedFreshness"
                visible: !overview.currentPair && !overview.previousPair && !overview.protectedFallback
                text: overview.historicalProtected ? qsTr("Naposledy ověřeno") : qsTr("Ověřuje se…")
            }
        }
    }
    CaptionText {
        objectName: "pendingMigrationBalanceHint"
        visible: overview.migrationPending
        text: qsTr("Převod čeká na potvrzení")
        color: "#82572b"
    }
    Rectangle { Layout.fillWidth: true; height: 1; color: "#cfbc98" }
    CaptionText { objectName: "syncProgress"; text: overview.syncText; visible: text.length > 0 }
    ProgressBar {
        Layout.fillWidth: true
        visible: overview.syncInProgress
        value: Math.max(0, Math.min(1, overview.syncRatio))
        indeterminate: overview.syncRatio >= 1
    }
    BookButton {
        objectName: "balanceDetails"
        Layout.fillWidth: true
        text: qsTr("Podrobnosti a nastavení")
        onClicked: overview.detailsRequested()
    }
}
