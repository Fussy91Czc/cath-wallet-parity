import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// QA specimen: no wallet, signer, persistence, network, or relay.
ScrollView {
    id: screen
    clip: true
    contentWidth: availableWidth
    property bool previewEnabled: false
    property QtObject fixture: null
    property var quote: null
    property string problem: ""
    property bool reviewed: false
    readonly property bool canReview: previewEnabled && quote !== null && !reviewed
    function invalidate() {
        if (fixture && typeof fixture.cancel === "function") fixture.cancel()
        quote = null; problem = ""; reviewed = false
    }
    function configureFixture() {
        if (fixture && typeof fixture.setEnabled === "function") fixture.setEnabled(previewEnabled)
    }
    onPreviewEnabledChanged: { invalidate(); configureFixture() }
    onFixtureChanged: { invalidate(); configureFixture() }
    onVisibleChanged: if (!visible) invalidate()
    function prepare() {
        invalidate()
        if (!previewEnabled || !fixture || !recipient.text.trim() || !amount.text.trim()) return
        const destination = recipient.text
        const requested = amount.text
        const q = fixture.preview(destination, requested)
        if (!q || !q.ok) {
            problem = q && q.reason === "insufficient"
                ? qsTr("Na platbu v této podobě nestačí dostupné prostředky. Snižte částku; nic se neodeslalo.")
                : qsTr("Tuto platbu nelze připravit. Zkontrolujte adresu nebo požádejte příjemce o nový platební požadavek. Nic se neodeslalo.")
            return
        }
        if (recipient.text !== destination || amount.text !== requested || !previewEnabled
                || typeof q.id !== "string" || !q.id
                || typeof fixture.matchesPreview !== "function"
                || !fixture.matchesPreview(q, destination, requested)
                || q.recipient !== destination || q.requested !== requested
                || typeof q.amount !== "string" || !q.amount
                || typeof q.fee !== "string" || !q.fee
                || ["classic", "pq", "staged"].indexOf(q.route) < 0
                || !Array.isArray(q.legs) || q.legs.length !== (q.route === "staged" ? 2 : 1)) {
            problem = qsTr("Náhled nesouhlasí s požadavkem. Nic se neodeslalo.")
            return
        }
        const entries = []
        for (let i=0; i<q.legs.length; ++i) {
            const l = q.legs[i]
            if (!l || (l.route !== "classic" && l.route !== "pq")
                    || (q.route === "staged" && l.route !== (i === 0 ? "classic" : "pq"))
                    || (q.route !== "staged" && (l.route !== q.route || l.recipient !== destination
                        || l.amount !== q.amount || l.fee !== q.fee))
                    || typeof l.recipient !== "string" || !l.recipient
                    || typeof l.amount !== "string" || !l.amount
                    || typeof l.fee !== "string" || !l.fee) {
                problem = qsTr("Náhled nesouhlasí s požadavkem. Nic se neodeslalo.")
                return
            }
            entries.push({route:l.route, recipient:l.recipient, amount:l.amount, fee:l.fee})
        }
        // Copy values so a fixture cannot change an already shown review by mutating its object.
        quote = {id:q.id, route:q.route, amount:q.amount, fee:q.fee, legs:entries}
    }
    function verifyFreshness() {
        if (!quote || reviewed) return
        if (!fixture || typeof fixture.stillCurrent !== "function"
                || !fixture.stillCurrent(quote.id, recipient.text, amount.text)) {
            invalidate()
            problem = qsTr("Náhled už není aktuální. Zkontrolujte platbu znovu. Nic se neodeslalo.")
        }
    }
    Timer {
        interval: 250; repeat: true
        running: screen.quote !== null && !screen.reviewed
        onTriggered: screen.verifyFreshness()
    }
    function routeLabel(route) {
        return route === "classic" ? qsTr("Běžná") : route === "pq"
            ? qsTr("Postkvantová") : qsTr("Dvě samostatné transakce")
    }
    ColumnLayout {
        width: screen.availableWidth
        spacing: 10
        Label { Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth; wrapMode: Text.Wrap; text: qsTr("Odeslat CATH") }
        TextField {
            id: recipient
            objectName: "unifiedRecipient"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            placeholderText: qsTr("Adresa nebo platební požadavek")
            Accessible.name: placeholderText
            onTextChanged: screen.invalidate()
        }
        TextField {
            id: amount
            objectName: "unifiedAmount"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            placeholderText: qsTr("Částka v CATH")
            Accessible.name: placeholderText
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            onTextChanged: screen.invalidate()
        }
        Button {
            objectName: "unifiedPreview"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            enabled: screen.previewEnabled && screen.fixture !== null
                     && recipient.text.trim().length > 0 && amount.text.trim().length > 0
            text: qsTr("Zkontrolovat platbu")
            onClicked: screen.prepare()
        }
        Label {
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            visible: !screen.previewEnabled || !!screen.problem
            text: !screen.previewEnabled ? qsTr("Zkušební náhled je vypnutý. Nic se neodesílá.") : screen.problem
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            visible: screen.quote !== null
            text: visible ? qsTr("%1 · %2 CATH · Poplatky: %3 CATH")
                .arg(screen.routeLabel(screen.quote.route)).arg(screen.quote.amount).arg(screen.quote.fee) : ""
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "unifiedStagedWarning"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            visible: screen.quote !== null && screen.quote.route === "staged"
            text: qsTr("Části se nepotvrzují společně. První může projít a druhá selhat. Další část vyžaduje nové potvrzení.")
            wrapMode: Text.Wrap
        }
        Repeater {
            model: screen.quote ? screen.quote.legs : []
            Label {
                Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
                wrapMode: Text.WrapAnywhere
                text: qsTr("%1 · Příjemce: %2 · %3 CATH · Poplatek: %4 CATH")
                    .arg(screen.routeLabel(modelData.route)).arg(modelData.recipient)
                    .arg(modelData.amount).arg(modelData.fee)
            }
        }
        Button {
            objectName: "unifiedReviewAcknowledge"
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            visible: screen.quote !== null
            enabled: screen.canReview
            text: qsTr("Potvrdit pouze zkušební náhled")
            onClicked: {
                if (!screen.canReview) return
                if (screen.fixture && typeof screen.fixture.acknowledge === "function"
                        && screen.fixture.acknowledge(screen.quote.id, recipient.text, amount.text)) {
                    screen.reviewed = true
                } else {
                    screen.invalidate()
                    screen.problem = qsTr("Náhled už není aktuální. Zkontrolujte platbu znovu. Nic se neodeslalo.")
                }
            }
        }
        Label {
            Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.maximumWidth: screen.availableWidth
            visible: screen.reviewed
            text: qsTr("Náhled potvrzen. Nic se nepodepsalo ani neodeslalo.")
            wrapMode: Text.Wrap
        }
    }
}


