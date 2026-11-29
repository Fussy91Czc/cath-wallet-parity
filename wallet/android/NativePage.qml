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
    property bool batchMode: false
    property string lastSeenTransfer: ""
    Connections {
        target: nativeWallet
        function onChanged() {
            const id = nativeWallet.transferId
            if (!nativeWallet.open || (id && id !== sheet.lastSeenTransfer && !nativeWallet.review.id)) {
                batchInput.clear()
                if (!nativeWallet.open)
                    sheet.batchMode = false
            }
            sheet.lastSeenTransfer = id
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
        batchInput.clear()
        batchMode = false
        receiveSymbol.clear()
        nativeWallet.clearInvoice()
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
    Component.onCompleted: { initialized = true; showGenesis = page === 2 && hasProof }
    onPageChanged: {
        if (!initialized) return
        if (page !== 2) { receiveSymbol.clear(); nativeWallet.clearInvoice() }
        clearSecrets()
        manager.reset()
        validation = ""
        restoring = false
        showBooks = false
        showGenesis = page === 2 && hasProof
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
        visible: sheet.page === 0 && nativeWallet.open
        Layout.fillWidth: true
        Paragraph { text: qsTr("Zůstatek"); font.bold: true }
        Paragraph { text: (nativeWallet.balance || "—") + " CATH"; color: "#68291f"; font.pixelSize: 28 }
        Paragraph { text: qsTr("K odeslání · %1 CATH").arg(nativeWallet.unlocked || "—") }
        Paragraph {
            objectName: "syncProgress"
            text: {
                if (nativeWallet.syncStatus)
                    return nativeWallet.syncStatus
                const scanned = nativeWallet.scannedBlocks
                const total = nativeWallet.networkBlocks
                if (scanned < 0 || total < 1)
                    return qsTr("Zjišťuji stav synchronizace…")
                const pending = Math.max(0, total - scanned)
                const percent = pending === 0 ? 100 : Math.floor(scanned * 10000 / total) / 100
                return qsTr("Synchronizace · %1 % · Zbývá bloků %2").arg(percent.toLocaleString(Qt.locale(), "f", 2)).arg(pending)
            }
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: nativeWallet.scannedBlocks >= 0 && nativeWallet.networkBlocks > 0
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
        BookButton { Layout.fillWidth: true; enabled: !nativeWallet.busy; text: qsTr("Obnovit zůstatek"); onClicked: nativeWallet.refresh() }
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
        Paragraph { text: qsTr("K odeslání · %1 CATH").arg(nativeWallet.unlocked || "—") }
        BookButton {
            Layout.fillWidth: true
            visible: !nativeWallet.review.id
            enabled: !nativeWallet.busy
            text: batchMode ? qsTr("Jedna platba") : qsTr("Hromadná platba")
            onClicked: batchMode = !batchMode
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
                enabled: !nativeWallet.busy && batchInput.text.trim().length > 0
                text: qsTr("Zkontrolovat hromadnou platbu")
                onClicked: nativeWallet.prepareBatch(batchInput.text)
            }
        }
        BookField { id: recipient; Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id; placeholderText: qsTr("Nativní adresa příjemce"); Accessible.name: placeholderText }
        BookField { id: amount; Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id; placeholderText: qsTr("Částka v CATH"); Accessible.name: placeholderText; inputMethodHints: Qt.ImhFormattedNumbersOnly }
        BookField {
            id: sendSymbol; objectName: "sendVariableSymbol"
            Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id
            placeholderText: qsTr("Variabilní symbol (nepovinný)"); Accessible.name: placeholderText
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /[0-9]{0,10}/ }
        }
        BookButton {
            Layout.fillWidth: true; visible: !batchMode && !nativeWallet.review.id; enabled: !nativeWallet.busy; primary: true
            text: qsTr("Zkontrolovat platbu"); onClicked: nativeWallet.prepare(recipient.text,amount.text,sendSymbol.text)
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
        Paragraph { visible: !!nativeWallet.review.variableSymbol; text: qsTr("Variabilní symbol · %1").arg(nativeWallet.review.variableSymbol || "") }
        BookButton {
            Layout.fillWidth: true; visible: Boolean(nativeWallet.review.id); enabled: !nativeWallet.busy; primary: true
            text: nativeWallet.review.committed ? qsTr("Zopakovat předání této platby") : qsTr("Potvrdit a odeslat")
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
        Paragraph { visible: Boolean(nativeWallet.transferId); text: qsTr("ID transakce\n%1").arg(nativeWallet.transferId); wrapMode: Text.WrapAnywhere }
    }
    ColumnLayout {
        Layout.fillWidth: true; visible: sheet.page === 2 && nativeWallet.open
        ColumnLayout {
            Layout.fillWidth: true
            visible: !sheet.showGenesis
            Paragraph { text: qsTr("Tuto adresu můžeš dát plátci nebo zadat mineru pro výplatu z poolu.") }
            Paragraph { text: nativeWallet.address; wrapMode: Text.WrapAnywhere; color: "#68291f"; font.pixelSize: 17 }
            BookButton { Layout.fillWidth: true; text: qsTr("Zkopírovat příjmovou adresu"); onClicked: nativeWallet.copyAddress() }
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
        BookButton { Layout.fillWidth: true; text: qsTr("Aktualizovat historii"); enabled: !nativeWallet.busy; onClicked: nativeWallet.refresh() }
        Paragraph { visible: nativeWallet.history.length === 0 && !nativeWallet.busy; text: qsTr("Kniha zatím neobsahuje žádnou platbu.") }
        Repeater {
            model: nativeWallet.history
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                Paragraph { text: qsTranslate("Runtime", modelData.kind) + " · " + modelData.amount + " CATH"; font.bold: true }
                Paragraph { text: modelData.height >= 0 ? qsTr("Blok %1").arg(modelData.height) : qsTr("Čeká v síti") }
                Paragraph { visible: !!modelData.variableSymbol; text: qsTr("Variabilní symbol · %1").arg(modelData.variableSymbol || "") }
                Paragraph { text: modelData.id; wrapMode: Text.WrapAnywhere; font.pixelSize: 12 }
            }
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
