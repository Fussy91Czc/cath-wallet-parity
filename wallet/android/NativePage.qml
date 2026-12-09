import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: sheet
    required property int page
    signal requestedTop()
    signal returnToAltar()
    readonly property bool stakingReview: nativeWallet.review.kind === "stake" || nativeWallet.review.kind === "unstake"
    property bool showGenesis: false
    property bool showPool: false
    property bool showChallenge: false
    property int exportResult: 0
    readonly property bool hasProof: nativeWallet.genesisProof.length > 0
    onHasProofChanged: if (hasProof && showGenesis && page === 2) Qt.callLater(requestedTop)

    function openGenesis() {
        genesisPassword.clear()
        showChallenge = false
        exportResult = 0
        showPool = false
        showGenesis = true
        requestedTop()
    }
    function signProof() {
        nativeWallet.signGenesisAddress(genesisPassword.text)
        genesisPassword.clear()
        Qt.inputMethod.hide()
    }
    Connections {
        target: mobile
        function onScanned(address) {
            if (sheet.page === 1 && nativeWallet.open && !sheet.batchMode && !nativeWallet.review.id)
                recipient.text = address
        }
    }
    property bool batchMode: false
    property bool showContacts: false
    property bool contactsNeedLoad: false
    function loadVisibleContacts() {
        if (showContacts && contactsNeedLoad && nativeWallet.open && !nativeWallet.busy) {
            contactsNeedLoad = false
            nativeWallet.loadContacts()
        }
    }
    onShowContactsChanged: {
        contactsNeedLoad = showContacts
        editContact = false
        contactSearch.clear()
        if (showContacts) loadVisibleContacts()
    }
    function chooseContact(address) {
        recipient.text = address
        showContacts = false
        Qt.inputMethod.hide()
        requestedTop()
    }
    property bool editContact: false
    property int contactIndex: -1
    property string messageTxId: ""
    property string receivedMessage: ""
    property string lastSeenTransfer: ""
    property int historyLimit: 30
    readonly property var filteredHistory: nativeWallet.history.filter(function(row) {
        const filter = historyFilter ? historyFilter.currentIndex : 0
        if (filter === 1 && !row.incoming) return false
        if (filter === 2 && (row.incoming || row.category === "genesis")) return false
        if (filter === 3 && row.height >= 0 && !row.failed) return false
        const q = historySearch ? historySearch.text.trim().toLocaleLowerCase() : ""
        const addresses = (row.destinations || []).map(function(d) { return d.address }).join(" ")
        return !q || [row.id, row.amount, row.sourceAddress, row.accountAddress, row.variableSymbol, row.note, addresses].join(" ").toLocaleLowerCase().indexOf(q) >= 0
    })
    Connections {
        target: nativeWallet
        function onChanged() {
            if (sheet.contactsNeedLoad && !nativeWallet.busy) Qt.callLater(sheet.loadVisibleContacts)
            const id = nativeWallet.transferId
            if (!nativeWallet.open || (id && id !== sheet.lastSeenTransfer && !nativeWallet.review.id)) {
                recipient.clear()
                amount.clear()
                sendSymbol.clear()
                sendMessage.clear()
                wallet.clearVoice()
                batchInput.clear()
                if (!nativeWallet.open)
                    sheet.batchMode = false
            }
            sheet.lastSeenTransfer = id
        }
        function onContactSaved() {
            contactName.clear(); contactAddress.clear()
            sheet.contactIndex = -1; sheet.editContact = false
        }
        function onPaymentMessageReceived(id, text) {
            sheet.messageTxId = id; sheet.receivedMessage = text
            paymentMessageDialog.open()
        }
        function onClosed() {
            paymentMessageDialog.close(); sheet.messageTxId = ""; sheet.receivedMessage = ""
            addressQrDialog.close(); addressQrDialog.address = ""; historySearch.clear(); historyFilter.currentIndex = 0; sheet.historyLimit = 30
            removeContact.close(); repairDialog.close()
            contactName.clear(); contactAddress.clear(); contactSearch.clear()
            sheet.showContacts = false; sheet.editContact = false; sheet.contactIndex = -1
        }
    }
    property bool restoring: false
    property bool showBooks: false
    property bool showBookActions: false
    onShowBooksChanged: if (!showBooks) showBookActions = false
    readonly property bool personalBook: walletBooks.entries.some(function(b) { return b.id === walletBooks.activeId && b.personal === true })
    property string validation: ""
    spacing: 10

    component Paragraph: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: "#564538"
        font.pixelSize: 15
        textFormat: Text.PlainText
    }
    component AddressQr: Image {
        id: qr
        required property string address
        visible: address.length > 0
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(sheet.width, 232)
        Layout.preferredHeight: Layout.preferredWidth
        fillMode: Image.PreserveAspectFit
        smooth: false
        cache: false
        source: visible ? mobile.qrImage(address) : ""
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("QR kód adresy")
        Accessible.description: address
        TapHandler { onTapped: sheet.showAddressQr(qr.address) }
    }
    function showAddressQr(address) {
        if (!nativeWallet.open || !address) return
        if (mobile.android) { mobile.showQr(address); return }
        addressQrDialog.address = address
        addressQrDialog.open()
    }
    Dialog {
        id: addressQrDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - 24, 450)
        property string address: ""
        title: qsTr("QR kód adresy")
        modal: true
        standardButtons: Dialog.Close
        onClosed: address = ""
        contentItem: ColumnLayout {
            Image {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.min(addressQrDialog.width - 40, 330)
                Layout.preferredHeight: Layout.preferredWidth
                source: addressQrDialog.address ? mobile.qrImage(addressQrDialog.address) : ""
                smooth: false; cache: false
                fillMode: Image.PreserveAspectFit
            }
            Paragraph { text: addressQrDialog.address; wrapMode: Text.WrapAnywhere; font.pixelSize: 13 }
            BookButton { Layout.fillWidth: true; text: qsTr("Zkopírovat adresu"); onClicked: nativeWallet.copyHistoryAddress(addressQrDialog.address) }
        }
    }
    FileDialog {
        id: scanQrFile
        title: qsTr("Načíst adresu z obrázku QR kódu")
        nameFilters: [qsTr("Obrázky (*.png *.jpg *.jpeg *.bmp *.webp)")]
        onAccepted: if (nativeWallet.open && sheet.page === 1) mobile.scanFile(selectedFile)
    }
    component ProofText: Paragraph {
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    component SecretField: BookField {
        Layout.fillWidth: true
        echoMode: TextInput.Password
        maximumLength: 256
        selectByMouse: false
        inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
    }
    property bool showingWords: Boolean(nativeWallet.words)
    function clearPaymentFields() {
        recipient.clear()
        amount.clear()
        sendSymbol.clear()
        sendMessage.clear()
        batchInput.clear()
        batchMode = false
        receiveSymbol.clear()
        nativeWallet.clearInvoice()
        wallet.clearVoice()
    }
    Dialog {
        id: paymentMessageDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: qsTr("Zpráva k platbě")
        modal: true; focus: true; margins: 12
        width: Math.min(600, parent ? parent.width - 24 : 320)
        height: Math.min(implicitHeight, parent ? parent.height - 24 : 500)
        standardButtons: Dialog.Close
        onClosed: { sheet.receivedMessage = ""; sheet.messageTxId = "" }
        contentItem: ColumnLayout {
            Paragraph { text: sheet.messageTxId; wrapMode: Text.WrapAnywhere; font.pixelSize: 12 }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.minimumHeight: 40
                Layout.preferredHeight: Math.min(300, messageBody.implicitHeight + 20)
                TextArea {
                    id: messageBody
                    text: sheet.receivedMessage
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    color: "#30221b"
                    Accessible.name: qsTr("Zpráva příjemci")
                }
            }
        }
    }
    Connections {
        target: walletBooks
        function onSwitching() { sheet.clearSecrets(); sheet.clearPaymentFields(); sheet.showBooks = false }
    }
    function clearSecrets() {
        password.clear()
        repeated.clear()
        genesisPassword.clear()
        if (manager) manager.clearSecrets()
        verifyPassword.clear()
        seedInput.clear()
        nativeWallet.hideWords()
    }
    property bool initialized: false
    Component.onCompleted: { initialized = true; showGenesis = page === 2 && hasProof && !mobile.android }
    onPageChanged: {
        if (!initialized) return
        if (page !== 1) showContacts = false
        if (page !== 2) { receiveSymbol.clear(); nativeWallet.clearInvoice() }
        clearSecrets()
        manager.reset()
        validation = ""
        restoring = false
        showBooks = false
        showGenesis = page === 2 && hasProof && !mobile.android
        showPool = false
        showChallenge = false
        exportResult = 0
    }
    Component.onDestruction: nativeWallet.hideWords()
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive) sheet.clearSecrets()
        }
    }

    Loader {
        Layout.fillWidth: true
        active: pqPayment !== null && nativeWallet.open && (sheet.page===1 || sheet.page===2)
        sourceComponent: Component { PostQuantumPayment {controller: pqPayment; receiving: sheet.page===2} }
    }
    Paragraph {
        text: qsTr("Nativní CATH · hlavní síť")
        font.bold: true
        color: "#68291f"
    }

    ColumnLayout {
        visible: !nativeWallet.open
        Layout.fillWidth: true
        spacing: 8
        Paragraph {
            text: nativeWallet.exists ? qsTr("Odemkni svou peněženku heslem.")
                 : sheet.restoring ? qsTr("Opiš Boží slova ve stejném pořadí a zvol heslo pro toto zařízení.")
                                   : qsTr("Založ si peněženku nebo ji obnov ze svých Božích slov.")
        }
        TextArea {
            id: seedInput
            visible: sheet.restoring && !nativeWallet.exists
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            wrapMode: TextEdit.Wrap
            color: "#30221b"
            placeholderText: qsTr("Obnovovací fráze v původním pořadí")
            Accessible.name: placeholderText
            selectByMouse: false
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            background: Rectangle { color: "#fffaee"; radius: 4; border.color: "#cabb9d" }
        }
        BookButton {
            visible: mobile.android && mobile.enrolled && nativeWallet.exists
            Layout.fillWidth: true; enabled: !nativeWallet.busy
            text: qsTr("Odemknout biometrií"); onClicked: mobile.unlock()
        }
        Paragraph { visible: mobile.android && mobile.status.length > 0; text: mobile.status }
        SecretField { id: password; objectName: "unlockPassword"; Accessible.name: placeholderText; placeholderText: qsTr("Heslo peněženky") }
        SecretField { id: repeated; visible: !nativeWallet.exists; Accessible.name: placeholderText; placeholderText: qsTr("Zopakuj heslo") }
        BookButton {
            Layout.fillWidth: true; primary: true; enabled: !nativeWallet.busy
            text: nativeWallet.exists ? qsTr("Odemknout peněženku") : sheet.restoring ? qsTr("Obnovit peněženku") : qsTr("Vytvořit peněženku")
            onClicked: {
                if (!nativeWallet.exists && password.text !== repeated.text) {
                    sheet.validation = QT_TR_NOOP("Zadaná hesla se neshodují.")
                    return
                }
                if (sheet.restoring && !seedInput.text.trim()) {
                    sheet.validation = QT_TR_NOOP("Zadej obnovovací frázi.")
                    return
                }
                sheet.validation = ""
                nativeWallet.access(password.text, sheet.restoring ? seedInput.text : "")
                sheet.clearSecrets()
            }
        }
        BookButton {
            Layout.fillWidth: true; visible: !nativeWallet.exists; enabled: !nativeWallet.busy
            text: sheet.restoring ? qsTr("Založit novou peněženku") : qsTr("Obnovit z Božích slov")
            onClicked: { sheet.clearSecrets(); sheet.restoring = !sheet.restoring; sheet.validation = "" }
        }
    }
    BookButton {
        Layout.fillWidth: true
        objectName: "walletSwitcher"
        visible: (sheet.page === 0 || sheet.page === 2) && (nativeWallet.exists || walletBooks.entries.length > 0)
        text: qsTr("Moje peněženky")
        onClicked: { sheet.showBooks = !sheet.showBooks; manager.reset(); sheet.requestedTop() }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: (sheet.page === 0 || sheet.page === 2) && sheet.showBooks
        Repeater {
            model: walletBooks.entries.length > 0 ? walletBooks.entries
                : nativeWallet.open ? [{id: walletBooks.activeId, address: nativeWallet.address}] : []
            BookButton {
                required property var modelData
                Layout.fillWidth: true
                selected: modelData.id === walletBooks.activeId
                text: (selected ? qsTr("Vybraná peněženka") : qsTr("Otevřít peněženku")) + " · " + modelData.address.substring(0,10) + "…" + modelData.address.slice(-8)
                Accessible.description: modelData.address
                enabled: !selected && !walletBooks.busy && !nativeWallet.busy
                onClicked: { sheet.clearSecrets(); walletBooks.select(modelData.id) }
            }
        }
        BookButton {
            Layout.fillWidth: true; visible: nativeWallet.open
            text: qsTr("Přidat nebo obnovit peněženku")
            onClicked: { manager.reset(); sheet.showBookActions = !sheet.showBookActions }
        }
        Paragraph { visible: !!walletBooks.status; text: qsTranslate("Runtime",walletBooks.status) }
    }
    BooksPage {
        id: manager
        Layout.fillWidth: true
        visible: (sheet.showBooks && sheet.showBookActions && nativeWallet.open) || sheet.page === 4 && nativeWallet.open || (!nativeWallet.exists && !nativeWallet.open && (sheet.page === 0 || sheet.page === 4))
        onFinished: { sheet.validation = ""; sheet.showBookActions = false }
    }
    ColumnLayout {
        id: balanceOverview
        objectName: "balanceOverview"
        visible: sheet.page === 0 && nativeWallet.open
        Layout.fillWidth: true
        readonly property var pq: typeof pqStatusBadge === "undefined" ? null : pqStatusBadge
        readonly property bool pqVerified: nativeWallet.open && nativeWallet.syncReady && pq !== null
            && pq.balanceVerified && typeof pq.amount === "string" && pq.amount.length > 0
        readonly property string combined: pq !== null && typeof pq.combinedAmount === "string" ? pq.combinedAmount : ""
        readonly property string confirmedNative: pq !== null && typeof pq.confirmedNativeAmount === "string" ? pq.confirmedNativeAmount : ""
        readonly property var migration: typeof pqMigration === "undefined" || pqMigration === null ? null : pqMigration.view
        readonly property bool migrationPending: migration !== null && migration.canReadStatus === true
            && typeof migration.lastTxid === "string" && migration.lastTxid.length > 0
            && (migration.state === "submitted" || migration.state === "pool")
        Paragraph { text: qsTr("Zůstatky peněženky"); font.bold: true }
        Paragraph {
            objectName: "combinedBalanceLine"
            text: balanceOverview.combined.length > 0
                ? qsTr("Celkem v peněžence · %1 CATH").arg(balanceOverview.combined)
                : qsTr("Celkem v peněžence · ověřuje se")
            font.bold: true
            font.pixelSize: 20
            color: "#68291f"
        }
        Paragraph {
            objectName: "classicBalanceLine"
            text: balanceOverview.confirmedNative.length > 0
                ? qsTr("Potvrzený běžný zůstatek · %1 CATH").arg(balanceOverview.confirmedNative)
                : nativeWallet.syncReady && nativeWallet.balance
                    ? qsTr("Běžný zůstatek · %1 CATH").arg(nativeWallet.balance)
                    : qsTr("Běžný zůstatek · ověřuje se")
            color: "#68291f"
        }
        Paragraph {
            objectName: "classicSendableLine"
            text: nativeWallet.syncReady && nativeWallet.unlocked
                ? qsTr("K odeslání z běžného zůstatku · %1 CATH").arg(nativeWallet.unlocked)
                : qsTr("K odeslání z běžného zůstatku · neověřeno")
        }
        Paragraph {
            objectName: "protectedBalanceLine"
            text: balanceOverview.pqVerified
                ? qsTr("Postkvantové prostředky · %1 CATH ověřeno").arg(balanceOverview.pq.amount)
                : balanceOverview.pq !== null && balanceOverview.pq.lastKnownAmount
                    ? qsTr("Postkvantové prostředky · naposledy ověřeno %1 CATH (aktualizuji)").arg(balanceOverview.pq.lastKnownAmount)
                    : qsTr("Postkvantové prostředky · zatím neověřeno (neznamená nulu)")
        }
        Paragraph {
            objectName: "combinedBalanceHint"
            text: qsTr("Součet tvoří potvrzené běžné a PQ prostředky včetně dosud neuvolněných. Při odesílání se oba druhy prostředků používají samostatně.")
        }
        Paragraph {
            objectName: "pendingMigrationBalanceHint"
            visible: balanceOverview.migrationPending
            text: qsTr("Převod pod PQ ochranu čeká na potvrzení v bloku. Do té doby zůstává v potvrzeném běžném zůstatku, ale není dostupný k dalšímu odeslání. Po potvrzení se částka přesune do PQ prostředků a odečte se skutečný poplatek.")
        }
        PostQuantumBadge { visible: sheet.page === 0 }
        Paragraph {
            objectName: "syncProgress"
            text: {
                if (nativeWallet.syncStatus)
                    return nativeWallet.syncStatus
                const scanned = nativeWallet.scannedBlocks
                const total = nativeWallet.networkBlocks
                if (scanned < 0 || total < 1)
                    return qsTr("Zjišťuji stav synchronizace…")
                if (!nativeWallet.syncReady) return qsTr("Ověřuji zůstatek peněženky…")
                const pending = Math.max(0, total - scanned)
                const percent = pending === 0 ? 100 : Math.floor(scanned * 10000 / total) / 100
                return qsTr("Synchronizace · %1 % · Zbývá bloků %2").arg(percent.toLocaleString(Qt.locale(), "f", 2)).arg(pending)
            }
        }
        Paragraph {
            visible: nativeWallet.scannedBlocks >= 0 && nativeWallet.networkBlocks > 0
            text: qsTr("Bloky peněženky / sítě: %1 / %2").arg(nativeWallet.scannedBlocks).arg(nativeWallet.networkBlocks)
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: nativeWallet.scannedBlocks >= 0 && nativeWallet.networkBlocks > 0
            indeterminate: !nativeWallet.syncReady && nativeWallet.scannedBlocks >= nativeWallet.networkBlocks
            value: visible ? Math.min(1, nativeWallet.scannedBlocks / nativeWallet.networkBlocks) : 0
        }
        Paragraph { visible: nativeWallet.manaConfirmed.length > 0; text: qsTr("Mana · potvrzená, čeká na dozrání · %1 CATH").arg(nativeWallet.manaConfirmed) }
        Paragraph { visible: nativeWallet.manaAvailable.length > 0; text: qsTr("Mana · dostupná · %1 CATH").arg(nativeWallet.manaAvailable) }
        Paragraph { visible: Boolean(nativeWallet.parishStatus.observed)
            text: qsTr("Farnost · %1\nČeká na potvrzení · %2 dokladů\nKarma · %3   Aura · %4/7\nStrážce brány · %5\nDostupný příděl · %6 CATH")
                .arg(nativeWallet.parishStatus.observed || "").arg(nativeWallet.parishStatus.waiting || 0)
                .arg(qsTranslate("Runtime", nativeWallet.parishStatus.karma || "")).arg(nativeWallet.parishStatus.aura || 0)
                .arg(nativeWallet.parishStatus.guardians || 0).arg(nativeWallet.parishStatus.room || "—") }
        BookButton { Layout.fillWidth: true; enabled: !nativeWallet.busy; text: qsTr("Načíst záznam farnosti"); onClicked: parishFile.open() }
        FileDialog { id: parishFile; title: qsTr("Záznam farnosti CATH"); nameFilters: ["JSON (*.json)"]
            onAccepted: nativeWallet.importParish(selectedFile) }
        BookButton { Layout.fillWidth: true; enabled: !nativeWallet.busy; text: qsTr("Synchronizovat peněženku"); onClicked: nativeWallet.refresh() }
        BookButton {
            Layout.fillWidth: true
            enabled: !nativeWallet.busy
            text: qsTr("Opravit historii peněženky")
            onClicked: repairDialog.open()
        }
        Dialog {
            id: repairDialog
            parent: Overlay.overlay
            anchors.centerIn: parent
            width: Math.min(550, parent ? parent.width - 24 : 320)
            margins: 12; focus: true
            title: qsTr("Opravit historii peněženky")
            standardButtons: Dialog.Ok | Dialog.Cancel
            modal: true
            contentItem: Text {
                wrapMode: Text.Wrap
                text: qsTr("Znovu načte historii blockchainu bez změny adresy a klíčů. Neodešle žádné mince.")
            }
            onAccepted: nativeWallet.repairHistory()
        }
    }
    StakingPage {
        Layout.fillWidth: true
        visible: sheet.page === 8
        hasStakingReview: sheet.stakingReview
    }
    Paragraph {
        visible: sheet.page === 1 && nativeWallet.open && sheet.stakingReview
        text: qsTr("Rozpracovanou stakingovou transakci najdeš v kapitole Staking.")
    }
    ColumnLayout {
        visible: sheet.page === 1 && nativeWallet.open && !sheet.stakingReview
        Layout.fillWidth: true
        Paragraph { text: qsTr("K odeslání · %1 CATH").arg(nativeWallet.syncReady ? (nativeWallet.unlocked || "—") : "—") }
        BookButton {
            Layout.fillWidth: true
            visible: !nativeWallet.review.id
            enabled: !nativeWallet.busy
            text: batchMode ? qsTr("Jedna platba") : qsTr("Hromadná platba")
            onClicked: { batchMode = !batchMode; wallet.clearVoice() }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: batchMode && !nativeWallet.review.id
            Paragraph { text: qsTr("Na každý řádek vlož adresu;částku nebo CSV adresa,částka. Použij 2 až 100 různých adres bez VS.") }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 132
                contentWidth: availableWidth
                clip: true
                TextArea {
                    id: batchInput
                    objectName: "batchRecipients"
                    placeholderText: qsTr("Adresa1;1,5\nAdresa2;2,75")
                    Accessible.name: qsTr("Adresy a částky hromadné platby")
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.WrapAnywhere
                    readOnly: nativeWallet.busy
                    selectByMouse: true
                    background: Rectangle { color: "#fffaf0"; border.color: "#b6a885"; radius: 4 }
                }
            }
            BookButton {
                Layout.fillWidth: true
                primary: true
                enabled: !nativeWallet.busy && nativeWallet.syncReady && batchInput.text.trim().length > 0
                text: qsTr("Zkontrolovat hromadnou platbu")
                onClicked: nativeWallet.prepareBatch(batchInput.text)
            }
        }
        Paragraph { visible: !batchMode && !nativeWallet.review.id; text: qsTr("Nativní adresa příjemce") }
        BookButton {
            visible: !sheet.batchMode && !nativeWallet.review.id
            Layout.fillWidth: true; enabled: !nativeWallet.busy
            text: mobile.android ? qsTr("Načíst adresu z QR kódu") : qsTr("Načíst adresu z obrázku QR kódu")
            onClicked: if (mobile.android) mobile.scan(); else scanQrFile.open()
        }
        BookField {
            id: recipient; objectName: "sendRecipient"; Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id; placeholderText: qsTr("Nativní adresa příjemce"); Accessible.name: placeholderText }
        Paragraph { visible: !batchMode && !nativeWallet.review.id && !!mobile.status; text: mobile.status }
        RowLayout {
            Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id
            BookButton {
                Layout.fillWidth: true; enabled: !nativeWallet.busy && recipient.text.trim().length > 0
                text: qsTr("Ověřit adresu (checksum)")
                onClicked: nativeWallet.checkRecipient(recipient.text)
            }
        }
        Paragraph {
            visible: !batchMode && !nativeWallet.review.id && nativeWallet.recipientValidation.address === recipient.text.trim() && !!nativeWallet.recipientValidation.state
            text: nativeWallet.recipientValidation.state === "valid" ? qsTr("Adresa CATH je platná. Ověř, že patří správnému příjemci.")
                : nativeWallet.recipientValidation.state === "checking" ? qsTr("Ověřuji adresu…")
                : nativeWallet.recipientValidation.state === "unavailable" ? qsTr("Adresu se nepodařilo ověřit.")
                : qsTr("Neplatná adresa nebo nesprávná síť.")
        }
        BookButton {
            Layout.fillWidth: true
            visible: !batchMode && !nativeWallet.review.id && nativeWallet.recipientValidation.address === recipient.text.trim() && nativeWallet.recipientValidation.state === "valid"
            text: qsTr("QR kód příjemce")
            onClicked: sheet.showAddressQr(recipient.text.trim())
        }
        BookButton {
            objectName: "openRecipientContacts"
            Layout.fillWidth: true
            visible: !batchMode && !nativeWallet.review.id
            text: qsTr("Adresář příjemců")
            onClicked: sheet.showContacts = !sheet.showContacts
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: sheet.showContacts && !batchMode && !nativeWallet.review.id
            BookField {
                id: contactSearch; Layout.fillWidth: true
                placeholderText: qsTr("Najít jméno nebo adresu")
                Accessible.name: placeholderText
            }
            Paragraph { text: qsTr("Kontakty jsou uložené v této peněžence.") }
            Paragraph { visible: !!nativeWallet.contactsStatus; text: nativeWallet.contactsStatus }
            BookButton {
                objectName: "retryRecipientContactsStore"
                Layout.fillWidth: true
                visible: nativeWallet.contactsSavePending
                enabled: !nativeWallet.busy
                text: qsTr("Zopakovat uložení adresáře")
                onClicked: nativeWallet.retryContactsStore()
            }
            ListView {
                id: contactsList
                objectName: "recipientContactsList"
                Layout.fillWidth: true
                Layout.preferredHeight: count ? Math.min(276, Math.max(72, contentHeight)) : 0
                clip: true
                spacing: 4
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                model: nativeWallet.contacts.filter(function(entry) {
                    const term = contactSearch.text.trim().toLocaleLowerCase()
                    return entry.name.toLocaleLowerCase().includes(term) || entry.address.toLocaleLowerCase().includes(term)
                })
                onModelChanged: positionViewAtBeginning()
                delegate: RowLayout {
                    id: contactRow
                    required property var modelData
                    width: contactsList.width - 8
                    height: implicitHeight
                    spacing: 4
                    BookButton {
                        Layout.fillWidth: true
                        objectName: "chooseRecipientContact"
                        Accessible.name: contactRow.modelData.name
                        Accessible.description: contactRow.modelData.address
                        leftPadding: 10; rightPadding: 10
                        contentItem: Column {
                            spacing: 3
                            Text {
                                width: parent.width; text: contactRow.modelData.name
                                textFormat: Text.PlainText; color: "#471e1b"; font.bold: true
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width; text: contactRow.modelData.address
                                textFormat: Text.PlainText; color: "#564538"; font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                            }
                        }
                        onClicked: sheet.chooseContact(contactRow.modelData.address)
                    }
                    BookButton {
                        text: "⋯"
                        Accessible.name: qsTr("Možnosti kontaktu %1").arg(contactRow.modelData.name)
                        enabled: !nativeWallet.contactsSavePending && !nativeWallet.busy
                        onClicked: contactOptions.open()
                        Menu {
                            id: contactOptions
                            x: parent.width - width
                            MenuItem {
                                text: qsTr("Upravit")
                                onTriggered: {
                                    sheet.contactIndex = contactRow.modelData.index
                                    contactName.text = contactRow.modelData.name
                                    contactAddress.text = contactRow.modelData.address
                                    sheet.editContact = true
                                }
                            }
                            MenuItem {
                                text: qsTr("Smazat")
                                onTriggered: {
                                    removeContact.index = contactRow.modelData.index
                                    removeContact.address = contactRow.modelData.address
                                    removeContact.open()
                                }
                            }
                        }
                    }
                }
            }
            Paragraph {
                visible: contactSearch.text.trim().length > 0 && contactsList.count === 0
                text: qsTr("Žádný odpovídající kontakt.")
            }
            Dialog {
                id: removeContact
                parent: Overlay.overlay
                anchors.centerIn: parent
                property int index: -1
                property string address: ""
                title: qsTr("Odstranit kontakt z adresáře?")
                modal: true; focus: true; margins: 12
                width: Math.min(550, parent ? parent.width - 24 : 320)
                standardButtons: Dialog.Yes | Dialog.No
                contentItem: Paragraph { text: removeContact.address; wrapMode: Text.WrapAnywhere }
                onAccepted: nativeWallet.deleteContact(index, address)
            }
            BookButton {
                Layout.fillWidth: true; enabled: !nativeWallet.busy && !nativeWallet.contactsSavePending
                text: qsTr("Přidat známou adresu")
                onClicked: { sheet.contactIndex = -1; contactName.clear(); contactAddress.text = recipient.text; sheet.editContact = true }
            }
            ColumnLayout {
                Layout.fillWidth: true; visible: sheet.editContact
                BookField { id: contactName; Layout.fillWidth: true; enabled: !nativeWallet.contactsSavePending; maximumLength: 80; placeholderText: qsTr("Jméno příjemce"); Accessible.name: placeholderText }
                BookField { id: contactAddress; Layout.fillWidth: true; enabled: !nativeWallet.contactsSavePending; maximumLength: 106; placeholderText: qsTr("Celá adresa CATH"); Accessible.name: placeholderText }
                BookButton {
                    Layout.fillWidth: true; enabled: !nativeWallet.busy && !nativeWallet.contactsSavePending; primary: true
                    text: qsTr("Uložit kontakt")
                    onClicked: nativeWallet.saveContact(contactName.text, contactAddress.text, sheet.contactIndex)
                }
                BookButton { Layout.fillWidth: true; text: qsTr("Zavřít úpravu kontaktu"); onClicked: sheet.editContact = false }
            }
        }
        Paragraph { visible: !batchMode && !nativeWallet.review.id; text: qsTr("Částka v CATH") }
        BookField { id: amount; objectName: "sendAmount"; Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id; placeholderText: qsTr("Částka v CATH"); Accessible.name: placeholderText; inputMethodHints: Qt.ImhFormattedNumbersOnly }
        Paragraph { visible: !batchMode && !nativeWallet.review.id; text: qsTr("Variabilní symbol (nepovinný)") }
        BookField {
            id: sendSymbol; objectName: "sendVariableSymbol"
            Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id
            placeholderText: qsTr("Variabilní symbol (nepovinný)"); Accessible.name: placeholderText
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /[0-9]{0,10}/ }
        }
        Paragraph { visible: !batchMode && !nativeWallet.review.id; text: qsTr("Zpráva pro příjemce (nepovinná)") }
        TextArea {
            id: sendMessage; objectName: "sendPaymentMessage"
            Layout.fillWidth: true; Layout.preferredHeight: 96
            visible: !batchMode && !nativeWallet.review.id
            placeholderText: qsTr("Zpráva se příjemci doručí šifrovaně k této platbě.")
            Accessible.name: qsTr("Zpráva pro příjemce")
            wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
            color: "#30221b"; selectByMouse: true
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
            background: Rectangle { color: "#fffaee"; radius: 4; border.color: "#cabb9d" }
        }
        Paragraph { visible: !batchMode && !nativeWallet.review.id; text: qsTr("Nejvýše 4096 bajtů v UTF-8. Příjemce potřebuje peněženku s podporou zpráv."); font.pixelSize: 12 }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !batchMode && !nativeWallet.review.id
            BookButton {
                Layout.fillWidth: true
                objectName: "recordPaymentVoice"
                enabled: !nativeWallet.busy
                text: wallet.recording ? qsTr("Ukončit nahrávání") : qsTr("Nahrát zvuk k platbě")
                onClicked: wallet.recording ? wallet.stopVoice() : wallet.startVoice()
            }
            Paragraph { text: qsTr("Zvuk: nejvýše 30 sekund. Mikrofon 256 kB, MP3 512 kB.") }
            BookButton {
                objectName: "attachPaymentMp3"
                Layout.fillWidth: true
                enabled: !nativeWallet.busy && !wallet.recording
                text: qsTr("Přiložit MP3")
                onClicked: paymentMp3.open()
            }
            FileDialog {
                id: paymentMp3
                title: qsTr("Vyber MP3 k platbě")
                nameFilters: ["MP3 (*.mp3 *.MP3)"]
                onAccepted: wallet.importMp3(selectedFile)
            }
            RowLayout {
                visible: wallet.audioReady
                BookButton {
                    Layout.fillWidth: true
                    text: qsTr("Přehrát nahrávku")
                    onClicked: wallet.playVoice()
                }
                BookButton {
                    text: qsTr("Odebrat")
                    onClicked: wallet.clearVoice()
                }
            }
            Paragraph { visible: !!wallet.audioError; text: wallet.audioError }
        }
        BookButton {
            Layout.fillWidth: true
            visible: !batchMode && !nativeWallet.review.id
            enabled: !nativeWallet.busy && !wallet.recording && nativeWallet.syncReady
            primary: true
            text: qsTr("Zkontrolovat platbu")
            onClicked: {
                if (wallet.audioReady)
                    nativeWallet.prepareWithVoice(recipient.text, amount.text, sendSymbol.text,
                                                  wallet.voiceData(), wallet.voiceFormat(), sendMessage.text)
                else
                    nativeWallet.prepare(recipient.text, amount.text, sendSymbol.text, sendMessage.text)
            }
        }

        BookButton {
            Layout.fillWidth: true
            visible: nativeWallet.genesisFounder && !nativeWallet.review.id
            enabled: !nativeWallet.busy && !wallet.recording && nativeWallet.syncReady
            text: qsTr("Připravit převod Genesis")
            onClicked: nativeWallet.prepareGenesisMigration()
        }
        Paragraph {
            visible: nativeWallet.review.kind === "genesis-migration"
            text: qsTr("Genesis: převod na vlastní adresu, nikoliv příjemci původní platby. Po potvrzení a odemčení nových výstupů znovu připrav původní platbu.")
        }
        Paragraph {
            visible: nativeWallet.review.kind === "batch"
            text: qsTr("%1 příjemců · 1 transakce\nCelkem · %2 CATH\nSíťový poplatek · %3 CATH")
                .arg((nativeWallet.review.recipients || []).length)
                .arg(nativeWallet.review.amount || "").arg(nativeWallet.review.fee || "")
        }
        Repeater {
            model: nativeWallet.review.kind === "batch" ? (nativeWallet.review.recipients || []) : []
            delegate: Paragraph {
                required property var modelData
                wrapMode: Text.WrapAnywhere
                text: qsTr("%1 CATH\n%2").arg(modelData.amount).arg(modelData.address)
            }
        }
        Paragraph {
            visible: Boolean(nativeWallet.review.id) && nativeWallet.review.kind !== "batch"; wrapMode: Text.WrapAnywhere
            text: nativeWallet.review.id ? qsTr("Příjemce\n%1\n\nČástka · %2 CATH\nSíťový poplatek · %3 CATH")
                .arg(nativeWallet.review.recipient).arg(nativeWallet.review.amount).arg(nativeWallet.review.fee) : ""
        }
        BookButton {
            Layout.fillWidth: true
            visible: Boolean(nativeWallet.review.id) && nativeWallet.review.kind !== "batch" && !!nativeWallet.review.recipient
            text: qsTr("QR kód příjemce")
            onClicked: sheet.showAddressQr(nativeWallet.review.recipient)
        }
        Paragraph {
            visible: Number(nativeWallet.review.partCount || 0) > 1
            wrapMode: Text.WrapAnywhere
            text: nativeWallet.review.committed
                ? qsTr("Odesílám část %1 z %2.").arg(nativeWallet.review.partNumber || 1).arg(nativeWallet.review.partCount || 1)
                : qsTr("Platba se odešle jako %1 transakcí. Částka i poplatek výše jsou součtem všech částí.").arg(nativeWallet.review.partCount || 1)
        }
        Paragraph { visible: !!nativeWallet.review.variableSymbol; text: qsTr("Variabilní symbol · %1").arg(nativeWallet.review.variableSymbol || "") }
        Paragraph { visible: nativeWallet.review.hasVoice === true; text: qsTr("Součástí platby je šifrovaná zvuková příloha.") }
        Paragraph { visible: nativeWallet.review.hasMessage === true; text: qsTr("Součástí platby je šifrovaná zpráva pro příjemce.") }
        Paragraph {
            visible: Boolean(nativeWallet.review.id)
            text: qsTr("ID rozpracované transakce\n%1").arg(nativeWallet.review.id || "")
            wrapMode: Text.WrapAnywhere; font.pixelSize: 12
        }
        BookButton {
            Layout.fillWidth: true; visible: Boolean(nativeWallet.review.id)
            text: qsTr("Zkopírovat ID transakce")
            onClicked: nativeWallet.copyTransactionId(nativeWallet.review.id)
        }
        BookButton {
            Layout.fillWidth: true; visible: Boolean(nativeWallet.review.id) && nativeWallet.review.committed
            enabled: !nativeWallet.busy
            text: qsTr("Ověřit stav platby")
            onClicked: nativeWallet.checkPendingPayment()
        }
        BookButton {
            Layout.fillWidth: true; visible: Boolean(nativeWallet.review.id); enabled: !nativeWallet.busy; primary: true
            text: nativeWallet.review.committed && nativeWallet.review.kind === "genesis-migration" ? qsTr("Ověřit převod Genesis v síti")
                : nativeWallet.review.committed ? qsTr("Zopakovat předání této platby")
                : nativeWallet.review.kind === "genesis-migration" ? qsTr("Potvrdit převod Genesis na vlastní adresu")
                : qsTr("Potvrdit a odeslat")
            onClicked: nativeWallet.send()
        }
        BookButton {
            Layout.fillWidth: true; visible: Boolean(nativeWallet.review.id) && !nativeWallet.review.committed
            enabled: !nativeWallet.busy; text: qsTr("Upravit platbu"); onClicked: nativeWallet.cancelReview()
        }
        BookButton {
            Layout.fillWidth: true
            visible: Boolean(nativeWallet.altarReceipt) && !nativeWallet.review.id
            text: qsTr("Zpět k Oltáři")
            onClicked: sheet.returnToAltar()
        }
        Paragraph { visible: Boolean(nativeWallet.transferId) && !nativeWallet.review.id; text: qsTr("ID poslední odeslané transakce\n%1").arg(nativeWallet.transferId); wrapMode: Text.WrapAnywhere }
    }
    ColumnLayout {
        Layout.fillWidth: true; visible: sheet.page === 2 && nativeWallet.open
        ColumnLayout {
            Layout.fillWidth: true
            visible: !sheet.showGenesis
            Paragraph { text: qsTr("Běžná příjmová adresa CATH (dosavadní ochrana). Tuto adresu můžeš dát plátci nebo zadat mineru pro výplatu z poolu.") }
            Paragraph { text: nativeWallet.address; wrapMode: Text.WrapAnywhere; color: "#68291f"; font.pixelSize: 17 }
            AddressQr { objectName: "receiveAddressQr"; address: nativeWallet.address }
            BookButton { Layout.fillWidth: true; text: qsTr("Zkopírovat příjmovou adresu"); onClicked: nativeWallet.copyAddress() }
            BookButton {
                Layout.fillWidth: true
                enabled: !nativeWallet.busy
                objectName: "registerPaymentVoice"
                text: qsTr("Ověřit příjem zpráv a zvuku k platbám")
                onClicked: nativeWallet.registerVoice()
            }
            Paragraph { text: qsTr("Variabilní symbol (nepovinný)") }
            BookField {
                id: receiveSymbol; objectName: "receiveVariableSymbol"; Layout.fillWidth: true
                placeholderText: qsTr("Variabilní symbol (nepovinný)"); Accessible.name: placeholderText
                inputMethodHints: Qt.ImhDigitsOnly
                validator: RegularExpressionValidator { regularExpression: /[0-9]{0,10}/ }
                onTextChanged: nativeWallet.clearInvoice()
            }
            BookButton {
                Layout.fillWidth: true; visible: receiveSymbol.text.length > 0 && !nativeWallet.invoiceAddress
                text: qsTr("Vytvořit adresu s VS"); enabled: !nativeWallet.busy
                onClicked: nativeWallet.makeInvoice(receiveSymbol.text)
            }
            Paragraph { visible: !!nativeWallet.invoiceAddress; text: nativeWallet.invoiceAddress; wrapMode: Text.WrapAnywhere }
            AddressQr { objectName: "invoiceAddressQr"; address: nativeWallet.invoiceAddress }
            BookButton { Layout.fillWidth: true; visible: !!nativeWallet.invoiceAddress; text: qsTr("Kopírovat adresu s VS"); onClicked: nativeWallet.copyInvoice() }
            BookButton {
                Layout.fillWidth: true
                primary: true
                text: sheet.hasProof ? qsTr("Zobrazit veřejný doklad") : qsTr("Potvrdit vlastnictví adresy pro genesis")
                onClicked: sheet.openGenesis()
            }
            BookButton {
                Layout.fillWidth: true
                text: qsTr("Přihlášení těžaře k poolu")
                onClicked: sheet.showPool = !sheet.showPool
            }
            ColumnLayout {
                visible: sheet.showPool
                Layout.fillWidth: true
                BookField { id: manaChallenge; Layout.fillWidth: true; maximumLength: 300; placeholderText: qsTr("Podpisová výzva farnosti RandomX") }
                BookButton { Layout.fillWidth: true; enabled: manaChallenge.text.length > 0 && !nativeWallet.busy
                    text: qsTr("Podepsat přihlášení těžaře"); onClicked: nativeWallet.signManaLogin(manaChallenge.text.trim()) }
                TextArea { Layout.fillWidth: true; visible: nativeWallet.manaSignature.length > 0; readOnly: true
                    wrapMode: TextEdit.WrapAnywhere; selectByMouse: true; text: nativeWallet.manaSignature; Accessible.name: qsTr("Podpis přihlášení") }
            }
        }
        ColumnLayout {
            id: proofPanel
            visible: sheet.showGenesis
            Layout.fillWidth: true
            spacing: 8
            ProofText {
                text: sheet.hasProof ? qsTr("Podepsáno a ověřeno v peněžence") : qsTr("Doklad o vlastnictví adresy")
                color: sheet.hasProof ? "#31523a" : "#68291f"
                font.bold: true
                font.pixelSize: 18
            }
            ColumnLayout {
                visible: !sheet.hasProof
                Layout.fillWidth: true
                ProofText {
                    text: nativeWallet.genesisFounder ? qsTr("Podepisuješ zakladatelskou adresu tohoto kandidáta genesis.")
                        : qsTr("Podepisuješ svou aktuální adresu. Zakladatelský výstup tohoto kandidáta patří jiné adrese.")
                }
                ProofText { text: nativeWallet.address; wrapMode: Text.WrapAnywhere }
                BookButton {
                    Layout.fillWidth: true
                    text: sheet.showChallenge ? qsTr("Skrýt podepisovanou výzvu") : qsTr("Zobrazit podepisovanou výzvu")
                    onClicked: sheet.showChallenge = !sheet.showChallenge
                }
                ProofText { visible: sheet.showChallenge; text: nativeWallet.genesisMessage; wrapMode: Text.WrapAnywhere; font.pixelSize: 13 }
                SecretField {
                    id: genesisPassword
                    enabled: !nativeWallet.genesisSigning
                    placeholderText: qsTr("Heslo peněženky")
                    Accessible.name: placeholderText
                    onAccepted: if (text.length && !nativeWallet.genesisSigning) sheet.signProof()
                }
                BookButton {
                    Layout.fillWidth: true
                    primary: true
                    enabled: !nativeWallet.genesisSigning
                    text: nativeWallet.genesisSigning ? qsTr("Podepisuji a ověřuji…") : qsTr("Podepsat vlastnictví adresy")
                    onClicked: {
                        if (!genesisPassword.text.length) genesisPassword.forceActiveFocus()
                        else sheet.signProof()
                    }
                }
                ProofText {
                    visible: nativeWallet.genesisError.length > 0 || (!genesisPassword.text.length && !nativeWallet.genesisSigning)
                    text: nativeWallet.genesisError.length ? qsTranslate("Runtime", nativeWallet.genesisError) : qsTr("Zadej heslo k otevřené peněžence.")
                    color: nativeWallet.genesisError.length ? "#882719" : "#564538"
                }
            }
            ColumnLayout {
                visible: sheet.hasProof
                Layout.fillWidth: true
                ProofText { text: qsTr("Tento veřejný JSON můžeš předat k ověření.") }
                BookButton {
                    Layout.fillWidth: true
                    primary: true
                    text: qsTr("Uložit JSON do souboru")
                    onClicked: proofFile.open()
                }
                BookButton {
                    Layout.fillWidth: true
                    text: qsTr("Zkopírovat JSON")
                    onClicked: sheet.exportResult = nativeWallet.copyGenesisProof() ? 1 : -1
                }
                ProofText {
                    visible: sheet.exportResult !== 0
                    color: sheet.exportResult > 0 ? "#31523a" : "#882719"
                    text: sheet.exportResult === 1 ? qsTr("Veřejný JSON je ve schránce.")
                        : sheet.exportResult === 2 ? qsTr("Soubor s veřejným JSON je uložený.")
                        : sheet.exportResult === -1 ? qsTr("Kopírování se nepodařilo ověřit. Doklad můžeš uložit do souboru.")
                        : qsTr("Soubor se nepodařilo uložit. Vyber jiné umístění.")
                }
                TextArea {
                    objectName: "publicGenesisJson"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                    text: nativeWallet.genesisProof
                    Accessible.name: qsTr("Veřejný JSON") + "\n" + text
                    font.pixelSize: 14
                    color: "#30221b"
                    padding: 9
                    background: Rectangle { color: "#fffaee"; radius: 4; border.color: "#cabb9d" }
                }
                FileDialog {
                    id: proofFile
                    fileMode: FileDialog.SaveFile
                    title: qsTr("Uložit JSON do souboru")
                    nameFilters: ["JSON (*.json)"]
                    defaultSuffix: "json"
                    currentFile: "file:///CATH-genesis-" + nativeWallet.address.slice(-8) + ".json"
                    onAccepted: sheet.exportResult = nativeWallet.saveGenesisProof(selectedFile) ? 2 : -2
                }
            }
            BookButton {
                Layout.fillWidth: true
                text: qsTr("Zpět na příjem")
                onClicked: { genesisPassword.clear(); sheet.showGenesis = false; sheet.requestedTop() }
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true; visible: sheet.page === 3 && nativeWallet.open
        BookButton {
            Layout.fillWidth: true
            enabled: !nativeWallet.busy
            text: qsTr("Zopakovat doručení zpráv a zvuku")
            onClicked: nativeWallet.retryVoice()
        }
        BookButton { Layout.fillWidth: true; text: qsTr("Aktualizovat historii"); enabled: !nativeWallet.busy; onClicked: nativeWallet.refresh() }
        BookField {
            id: historySearch; objectName: "historySearch"
            Layout.fillWidth: true; placeholderText: qsTr("Hledat adresu, TXID, částku nebo poznámku")
            Accessible.name: placeholderText
            onTextChanged: sheet.historyLimit = 30
        }
        ComboBox {
            id: historyFilter; objectName: "historyFilter"
            Layout.fillWidth: true
            model: [qsTr("Všechny platby"), qsTr("Příchozí"), qsTr("Odchozí"), qsTr("Čekající a neúspěšné")]
            onCurrentIndexChanged: sheet.historyLimit = 30
        }
        Paragraph { visible: !!nativeWallet.historyReceiptWarning; text: nativeWallet.historyReceiptWarning; color: "#993429" }
        Paragraph { text: qsTr("Záznamů: %1 z %2").arg(sheet.filteredHistory.length).arg(nativeWallet.history.length) }
        Paragraph { visible: nativeWallet.history.length === 0 && !nativeWallet.busy; text: qsTr("Kniha zatím neobsahuje žádnou platbu.") }
        Paragraph { visible: nativeWallet.history.length > 0 && sheet.filteredHistory.length === 0; text: qsTr("Žádná odpovídající platba.") }
        Repeater {
            model: sheet.filteredHistory.slice(0,sheet.historyLimit)
            delegate: ColumnLayout {
                id: txRow
                required property var modelData
                property bool expanded: false
                readonly property var destinations: modelData.destinations || []
                Layout.fillWidth: true
                spacing: 5
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#b6a885" }
                Paragraph {
                    text: qsTranslate("Runtime", txRow.modelData.kind) + " · " +
                          (txRow.modelData.incoming ? "+" : txRow.modelData.category === "genesis" || txRow.modelData.failed ? "" : "−") + txRow.modelData.amount + " CATH"
                    color: txRow.modelData.incoming ? "#35633b" : txRow.modelData.failed ? "#993429" : "#49392f"
                    font.bold: true; font.pixelSize: 18
                }
                Paragraph {
                    text: txRow.modelData.timestamp > 0 ? new Date(txRow.modelData.timestamp * 1000).toLocaleString(Qt.locale(), "dd.MM.yyyy HH:mm:ss") : qsTr("Datum: neověřeno")
                }
                Paragraph {
                    text: txRow.modelData.failed ? qsTr("Platba selhala") : txRow.modelData.height >= 0 ? qsTr("Blok %1").arg(txRow.modelData.height) : qsTr("Čeká v síti")
                }
                Paragraph {
                    objectName: "transactionConfirmations"
                    text: txRow.modelData.confirmations < 0 ? qsTr("Potvrzení: neověřeno")
                        : !nativeWallet.syncReady ? qsTr("Potvrzení: neověřeno (poslední načtený stav: %1)").arg(txRow.modelData.confirmations)
                        : qsTr("Potvrzení: %1").arg(txRow.modelData.confirmations)
                    font.bold: true
                }
                Paragraph {
                    visible: txRow.modelData.category !== "genesis"
                    font.pixelSize: 13; wrapMode: Text.WrapAnywhere
                    text: (txRow.modelData.incoming ?
                          (txRow.modelData.sourceAddress ? qsTr("Z vlastního účtu") : txRow.modelData.mining ? qsTr("Těžební odměna") : qsTr("Odesílatel skrytý")) :
                          (txRow.modelData.sourceAddress ? txRow.modelData.sourceAddress.slice(0,10)+"…"+txRow.modelData.sourceAddress.slice(-8) : qsTr("Zdroj neznámý"))) +
                          "  →  " + (txRow.destinations.length === 1 ?
                          txRow.destinations[0].address.slice(0,10)+"…"+txRow.destinations[0].address.slice(-8) :
                          txRow.destinations.length > 1 ? qsTr("%1 příjemců").arg(txRow.destinations.length) : qsTr("Příjemce neznámý"))
                }
                BookButton {
                    objectName: "transactionDetails"; Layout.fillWidth: true
                    text: txRow.expanded ? qsTr("Skrýt detail platby") : qsTr("Detail platby")
                    onClicked: txRow.expanded = !txRow.expanded
                }
                ColumnLayout {
                    Layout.fillWidth: true; visible: txRow.expanded
                    Paragraph { visible: txRow.modelData.category !== "genesis"; font.bold: true; text: txRow.modelData.incoming ? qsTr("Odesílatel") : qsTr("Z účtu (adresa účtu)") }
                    Paragraph {
                        visible: txRow.modelData.category !== "genesis"
                        text: txRow.modelData.sourceAddress || (txRow.modelData.mining ? qsTr("Odměna protokolu, bez odesílající peněženky.") :
                            txRow.modelData.incoming ? qsTr("Veřejná adresa odesílatele není ve stealth transakci dostupná.") :
                            qsTr("Zdrojová adresa se v místním záznamu nezachovala."))
                        wrapMode: Text.WrapAnywhere; font.pixelSize: 13
                    }
                    BookButton {
                        Layout.fillWidth: true; visible: !!txRow.modelData.sourceAddress
                        text: qsTr("Zkopírovat zdrojovou adresu")
                        onClicked: nativeWallet.copyHistoryAddress(txRow.modelData.sourceAddress)
                    }
                    Paragraph { visible: txRow.modelData.category !== "genesis"; font.bold: true; text: txRow.modelData.incoming ? qsTr("Na vlastní přijímací adresu") : qsTr("Příjemci") }
                    Paragraph {
                        visible: txRow.modelData.category !== "genesis" && txRow.destinations.length === 0
                        text: qsTr("Adresa příjemce není v místní historii dostupná. Nelze ji odvodit z blockchainu.")
                    }
                    Paragraph { visible: txRow.modelData.destinationSource === "local"; text: qsTr("Příjemce z dříve uloženého místního záznamu.") }
                    Repeater {
                        model: txRow.expanded ? txRow.destinations : []
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Paragraph { text: modelData.amount + " CATH"; font.bold: true }
                            Paragraph { text: modelData.address; wrapMode: Text.WrapAnywhere; font.pixelSize: 13 }
                            BookButton { Layout.fillWidth: true; text: qsTr("Zkopírovat adresu"); onClicked: nativeWallet.copyHistoryAddress(modelData.address) }
                            BookButton { Layout.fillWidth: true; text: qsTr("QR kód adresy"); onClicked: sheet.showAddressQr(modelData.address) }
                        }
                    }
                    Paragraph { visible: !!txRow.modelData.fee; text: qsTr("Síťový poplatek · %1 CATH").arg(txRow.modelData.fee) }
                    Paragraph {
                        visible: txRow.modelData.incoming && txRow.modelData.maturityRemaining > 0 && !txRow.modelData.failed
                        text: qsTr("Do běžného odemčení zbývá %1 bloků").arg(txRow.modelData.maturityRemaining)
                    }
                    Paragraph { visible: !!txRow.modelData.additionalLock; text: qsTr("Platba má další omezení odemčení.") }
                    Paragraph { visible: !!txRow.modelData.doubleSpendSeen; color: "#993429"; text: qsTr("Uzel hlásí možný dvojí výdaj. Platba není bezpečně potvrzena.") }
                    Paragraph { visible: !!txRow.modelData.variableSymbol; text: qsTr("Variabilní symbol · %1").arg(txRow.modelData.variableSymbol || "") }
                    Paragraph { visible: !!txRow.modelData.note; text: qsTr("Místní poznámka: %1").arg(txRow.modelData.note); wrapMode: Text.WrapAnywhere }
                    Paragraph { text: "TXID"; font.bold: true }
                    Paragraph { text: txRow.modelData.id; wrapMode: Text.WrapAnywhere; font.pixelSize: 12 }
                    BookButton { Layout.fillWidth: true; text: qsTr("Zkopírovat TXID"); onClicked: nativeWallet.copyTransactionId(txRow.modelData.id) }
                    BookButton {
                        Layout.fillWidth: true; objectName: "playTransactionVoice"
                        visible: nativeWallet.voiceIds.indexOf(txRow.modelData.id) >= 0
                        enabled: !nativeWallet.busy && !wallet.recording && !wallet.playing
                        text: qsTr("Otevřít zprávu / zvuk")
                        onClicked: nativeWallet.receiveVoice(txRow.modelData.id)
                    }
                }
            }
        }
        BookButton {
            Layout.fillWidth: true; visible: sheet.filteredHistory.length > sheet.historyLimit
            text: qsTr("Zobrazit dalších 30 plateb")
            onClicked: sheet.historyLimit += 30
        }
    }
    ColumnLayout {
        Layout.fillWidth: true; visible: sheet.page === 4 && nativeWallet.open
        Paragraph {
            text: sheet.personalBook ? qsTr("Tato peněženka používá tvá vlastní slova a šifrovaný soubor .cathkeys. Pro obnovu potřebuješ obojí.") : qsTr("Boží slova jsou obnovovací fráze tvé peněženky. Kdo je zná, může utratit její mince. Opiš si je v uvedeném pořadí.")
        }
        Paragraph {
            visible: !sheet.showingWords
            text: qsTr("Ani farář je po tobě chtít nebude.")
            font.italic: true
        }
        SecretField { id: verifyPassword; visible: !sheet.showingWords; Accessible.name: placeholderText; placeholderText: qsTr("Pro zobrazení znovu zadej heslo") }
        BookButton {
            objectName: "revealHolyWords"; Layout.fillWidth: true; visible: !sheet.showingWords; primary: true
            text: qsTr("Zobrazit Boží slova")
            onClicked: { if (sheet.personalBook) nativeWallet.revealPersonal(verifyPassword.text); else nativeWallet.reveal(verifyPassword.text); verifyPassword.clear(); Qt.inputMethod.hide() }
        }
        BookButton {
            Layout.fillWidth: true; visible: !sheet.showingWords && sheet.personalBook
            text: qsTr("Zobrazit nativních 25 slov")
            onClicked: { nativeWallet.reveal(verifyPassword.text); verifyPassword.clear(); Qt.inputMethod.hide() }
        }
        Paragraph {
            id: shown; objectName: "holyWordsText"; visible: sheet.showingWords
            text: sheet.showingWords ? nativeWallet.words.split(" ").map(function(w,i) { return (i+1) + ". " + w }).join("     ") : ""
            color: "#421e18"; font.pixelSize: 18
        }
        BookButton { Layout.fillWidth: true; visible: sheet.showingWords; text: qsTr("Skrýt Boží slova"); onClicked: nativeWallet.hideWords() }
        Paragraph { visible: sheet.showingWords; text: qsTr("Slova se sama skryjí po 30 sekundách.") }
    }
    Paragraph { visible: !(sheet.page === 2 && sheet.showGenesis && nativeWallet.open) && Boolean(sheet.validation || nativeWallet.status); text: qsTranslate("Runtime", sheet.validation || nativeWallet.status) }
    BookButton {
        visible: sheet.page === 0 && nativeWallet.open; Layout.fillWidth: true
        text: qsTr("Zamknout peněženku"); onClicked: { sheet.clearSecrets(); nativeWallet.lock() }
    }
}
