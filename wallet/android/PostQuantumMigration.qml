import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
ColumnLayout {
    id: panel
    required property var controller
    readonly property var info: controller.view
    property var nodeHost: null
    property bool feeOptionsOpen: false
    property bool reuseCancelledEntry: false
    property bool entryReady: false
    readonly property string entrySession: info.entrySession || info.owner
    function resetEntry() {
        source.text = ""
        fee.text = "0.10"
        disclosure.checked = false
        feeOptionsOpen = false
        reuseCancelledEntry = false
    }
    onEntrySessionChanged: if (entryReady) resetEntry()
    Component.onCompleted: entryReady = true
    signal backupRequested()
    signal nodeRequested()
    spacing: 7
    component Body: Text {Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#49392f"}
    component Action: BookButton {Layout.fillWidth: true; Accessible.name: text}
    Body {text: info.networkLab ? qsTr("Zkušební migrace CATH") : qsTr("Postkvantová migrace CATH"); font.bold: true}
    Body {objectName: "pqMigrationNetworkStatus"; visible: !info.networkLab; text: info.activationHeight > 0 ? qsTr("Navržená aktivace veřejné varianty: blok %1. Dokud vlastní uzel nepotvrdí tento plán, peněženka žádný převod neodešle. Soukromá varianta se tím neaktivuje.").arg(info.activationHeight) : qsTr("Veřejná PQ migrace v této verzi není aktivována. Mince zůstávají pod dosavadní ochranou.")}
    Body {text: qsTr("Částka této migrace bude veřejně viditelná v blockchainu. Každá jednotlivá dávka vyžaduje nové schválení. Kontrola potvrzení nikdy nic neodesílá.")}
    Body {visible: info.legacy.length>0; text: qsTr("Dostupné pod dosavadní ochranou: %1 CATH").arg(info.legacy)}
    Action {objectName:"pqMigrationScan";text:qsTr("Zjistit postkvantový zůstatek"); enabled:!info.busy && info.owner.length>0;onClicked:controller.scan()}
    Body {visible:info.pqTotal.length>0;text:qsTr("Poslední ověřený PQ zůstatek: %1 CATH celkem, %2 CATH dostupných.").arg(info.pqTotal).arg(info.pqAvailable)}
    Body {
        objectName: "pqMigrationReadiness"
        font.bold: true
        text: {
            switch(info.readiness) {
            case "locked": return qsTr("Odemkni peněženku.")
            case "inactive": return qsTr("Toto vydání nepodporuje aktivní PQ pravidla.")
            case "backup_error": return qsTr("Stav zálohy nelze bezpečně načíst. Nevytvářej nový klíč.")
            case "backup": return qsTr("Nejprve ověř svůj stávající záložní soubor a obnovovací kód.")
            case "visibility": return qsTr("Pro migraci zvol výše veřejnou částku. Soukromá varianta zatím není podporována.")
            case "node": return qsTr("Záloha je ověřena. Spusť a synchronizuj vlastní uzel CATH 1.2.0.")
            case "sync": return qsTr("Čekám na dokončení synchronizace peněženky.")
            case "verify": return qsTr("Ověř existující zálohu jednou v této otevřené peněžence. Nový klíč není potřeba.")
            case "history": return qsTr("Nejprve ověřím dříve schválené převody. Záloha zůstává ověřená.")
            case "other_payment": return qsTr("Nejprve dokonči nebo zruš rozpracovanou platbu.")
            case "busy": return qsTr("Peněženka právě pracuje. Dokončí probíhající operaci.")
            case "no_funds": return qsTr("Žádné dostupné původní mince k migraci. Příchozí a uzamčené mince musí nejprve dozrát.")
            default: return info.eligible && info.verifiedNow && !info.approved ? qsTr("Připraveno k převodu pod PQ ochranu.") : ""
            }
        }
        visible: text.length>0
    }
    Action {
        objectName:"pqMigrationVerifyBackup"
        visible:info.readiness==="backup" || info.readiness==="verify"
        text:qsTr("Ověřit existující zálohu")
        onClicked:panel.backupRequested()
    }
    Body {visible:panel.nodeHost !== null && (info.readiness==="node" || info.readiness==="sync");text:visible ? panel.nodeHost.status : ""}
    Body {visible:panel.nodeHost !== null && panel.nodeHost.running && (info.readiness==="node" || info.readiness==="sync");text:visible ? qsTr("Bloky: %1 / %2").arg(panel.nodeHost.height).arg(panel.nodeHost.targetHeight || "…") : ""}
    Action {
        objectName:"pqMigrationStartNode"
        visible:panel.nodeHost !== null && info.readiness==="node" && panel.nodeHost.supported && !panel.nodeHost.running
        enabled:visible && !panel.nodeHost.busy
        text:qsTr("Spustit vlastní uzel a synchronizovat")
        onClicked:panel.nodeHost.installAndStart()
    }
    Action {
        visible:panel.nodeHost !== null && (info.readiness==="node" || info.readiness==="sync" || info.state==="inactive")
        text:qsTr("Zkontrolovat vlastní uzel")
        onClicked:panel.nodeRequested()
    }
    Action {
        objectName: "pqMigrationStartNewBatch"
        visible: info.approved && info.newBatch !== true && !info.hasDraft
        enabled: info.activationHeight > 0 && !info.busy && info.canStartNewBatch === true
        text: qsTr("Pokračovat další dávkou")
        onClicked: {
            disclosure.checked = false
            if (!panel.reuseCancelledEntry) panel.resetEntry()
            panel.reuseCancelledEntry = false
            controller.startNewBatch()
        }
    }
    Body {
        objectName: "pqMigrationContinuationInfo"
        visible: info.approved && !info.hasDraft
        text: info.newBatch === true
            ? qsTr("Zadej, kolik chceš zabezpečit. Před odesláním uvidíš přesnou částku této dávky a její skutečný poplatek.")
            : qsTr("Pokračování nejprve zkontroluje předchozí převody a otevře přípravu nové dávky. Nic neodešle.")
    }
    readonly property bool preparingNew: !info.hasDraft &&
        ((!info.approved && !info.stopped && !info.paused) || info.newBatch === true)
    Action {
        objectName:"pqMigrationUseBalance"
        visible:panel.preparingNew && info.legacy.length>0 && info.eligible
        text:qsTr("Použít dostupný zůstatek")
        onClicked:source.text=info.legacy
    }
    Body {
        id: sourceLabel
        objectName: "pqMigrationSourceLabel"
        visible: panel.preparingNew
        font.bold: true
        text: qsTr("Kolik CATH chceš zabezpečit")
    }
    BookField {
        id:source;objectName:"pqMigrationSource";Layout.fillWidth:true;visible:panel.preparingNew
        placeholderText:qsTr("Částka v CATH")
        Accessible.name: sourceLabel.text
        Accessible.description: sourceHelp.text
        inputMethodHints:Qt.ImhFormattedNumbersOnly
    }
    Body {
        id: sourceHelp
        objectName: "pqMigrationSourceHelp"
        visible: panel.preparingNew
        text: qsTr("Z této částky se hradí i síťový poplatek. Přesnou částku pod ochranou uvidíš před odesláním.")
    }
    Body {
        objectName: "pqMigrationBatchHelp"
        visible: panel.preparingNew
        text: qsTr("Větší částka se převádí po dávkách. Jedna dávka zpracuje nejvýše 16 vstupů a může být menší než zadaná částka. Každou dávku schválíš zvlášť.")
    }
    Body {
        objectName: "pqMigrationFeeSummary"
        visible: panel.preparingNew
        text: qsTr("Limit síťového poplatku: %1 CATH. Skutečný poplatek se ukáže v náhledu.").arg(fee.text.trim().length > 0 ? fee.text : "—")
    }
    Action {
        objectName: "pqMigrationFeeOptions"
        visible: panel.preparingNew
        text: panel.feeOptionsOpen ? qsTr("Skrýt nastavení poplatku") : qsTr("Upravit maximální poplatek")
        onClicked: panel.feeOptionsOpen = !panel.feeOptionsOpen
    }
    Body {
        id: feeLabel
        objectName: "pqMigrationFeeLabel"
        visible: panel.preparingNew && panel.feeOptionsOpen
        font.bold: true
        text: qsTr("Maximální síťový poplatek za jednu dávku (CATH)")
    }
    BookField {
        id:fee;objectName:"pqMigrationFee";Layout.fillWidth:true
        visible:panel.preparingNew && panel.feeOptionsOpen
        text:"0.10"
        Accessible.name: feeLabel.text
        Accessible.description: feeHelp.text
        inputMethodHints:Qt.ImhFormattedNumbersOnly
    }
    Body {
        id: feeHelp
        objectName: "pqMigrationFeeHelp"
        visible: panel.preparingNew && panel.feeOptionsOpen
        text: qsTr("Tohle není částka převodu. Je to ochranný limit poplatku, nikoli odhad. Pokud nestačí, dávka se nepřipraví; limit můžeš upravit.")
    }
    CheckBox {
        id:disclosure;objectName:"pqMigrationDisclosure";Layout.fillWidth:true;visible:panel.preparingNew
        text:qsTr("Rozumím, že odeslaná částka této dávky bude veřejná.")
        Accessible.name: text
        implicitHeight: Math.max(44, contentItem.implicitHeight + topPadding + bottomPadding)
        contentItem: Text {
            text: disclosure.text
            font: disclosure.font
            color: "#49392f"
            leftPadding: disclosure.indicator.width + disclosure.spacing
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }
    Action {
        objectName:"pqMigrationPreview";visible:panel.preparingNew;text:qsTr("Připravit jednu dávku bez odeslání")
        enabled:info.activationHeight > 0 && info.canPreview && disclosure.checked
        onClicked:{panel.reuseCancelledEntry=false;controller.preview(source.text,fee.text,disclosure.checked);disclosure.checked=false}
    }
    Body {objectName:"pqMigrationReviewRequested";visible:info.hasDraft;text:visible?qsTr("Zadaná částka včetně poplatku: %1 CATH").arg(info.maxSource):""}
    Body {objectName:"pqMigrationReviewPrincipal";visible:info.hasDraft;font.bold:true;text:visible?qsTr("V této dávce zabezpečíš: %1 CATH").arg(info.principal):""}
    Body {objectName:"pqMigrationReviewFee";visible:info.hasDraft;text:visible?qsTr("Skutečný síťový poplatek: %1 CATH").arg(info.fee):""}
    Body {objectName:"pqMigrationReviewDebit";visible:info.hasDraft;font.bold:true;text:visible?qsTr("Celkem se z běžného zůstatku odečte: %1 CATH").arg(info.debit):""}
    Body {
        objectName:"pqMigrationReviewPartial"
        visible:info.hasDraft && info.partialBatch === true
        text:visible?qsTr("Tato dávka převede jen část. Ze zadané částky zbývá %1 CATH pro případné další dávky. Nyní je neodesíláš.").arg(info.unusedAmount):""
    }
    Body {visible:info.hasDraft;wrapMode:Text.WrapAnywhere;text:visible?qsTr("Cílový klíč %1 · ID transakce %2").arg(info.owner).arg(info.txid):""}
    Action {objectName:"pqMigrationApprove";visible:info.hasDraft;enabled:info.activationHeight > 0 && info.canApprove;text:qsTr("Schválit a odeslat jen tuto dávku");onClicked:controller.approve()}
    Action {objectName:"pqMigrationCancel";visible:info.hasDraft;text:qsTr("Zrušit bez odeslání");onClicked:{panel.reuseCancelledEntry=true;disclosure.checked=false;controller.discardPreview()}}
    Body {objectName:"pqMigrationLastTxid";visible:info.lastTxid.length>0;wrapMode:Text.WrapAnywhere;text:visible?qsTr("Poslední uložené ID transakce: %1").arg(info.lastTxid):""}
    Action {objectName:"pqMigrationRefresh";visible:info.approved;enabled:!info.busy && !info.hasDraft && info.canReadStatus;text:qsTr("Zkontrolovat potvrzení");onClicked:controller.refreshStatus()}
    Action {objectName:"pqMigrationStop";visible:info.approved && (!info.stopped || info.stopFailed || info.newBatch === true);text:qsTr("Ukončit další odesílání");onClicked:{panel.resetEntry();controller.stop()}}
    Body {visible:info.stopped && info.newBatch !== true;text:info.stopFailed ? qsTr("Odesílání bylo ihned zablokováno, ale trvalé zastavení se nepodařilo uložit. Zkus zastavení znovu.") : qsTr("Další odesílání bylo ukončeno. Již přijatou transakci síť stále může potvrdit.")}
    Body {visible:info.completed.length>0;text:qsTr("Potvrzené migrované prostředky: %1 CATH.").arg(info.completed)}
    Body {objectName:"pqMigrationStatus";text:{
        switch(info.state){
        case "inactive":return qsTr("Vlastní uzel nepotvrdil aktivaci správné sítě.")
        case "limits":return qsTr("Částka k zabezpečení musí být vyšší než maximální poplatek. Zkontroluj částku a nastavení poplatku.")
        case "consent":return qsTr("Původní peněženka nepotvrdila podepsaný rozpočet. Odesílání je pozastavené.")
        case "owner_proof":return qsTr("Nelze ověřit původní podpis k tomuto PQ klíči. Ověř existující zálohu; žádný nový převod nebyl odeslán.")
        case "inspect":return qsTr("Nativní peněženka nepotvrdila obsah podepsané transakce.")
        case "journal":return qsTr("Peněženka nemůže bezpečně přečíst nebo uložit schválení.")
        case "preparing":case "checking":return qsTr("Kontroluji peněženku, uzel a transakci…")
        case "submitted":case "pool":return qsTr("Transakce čeká na potvrzení v bloku.")
        case "saved":return qsTr("Schválená dávka je uložená. Po restartu se nebude automaticky odesílat.")
        case "uncertain":case "unavailable":return qsTr("Stav nelze potvrdit. Kontrola nic neodesílá.")
        case "missing":return qsTr("Dosavadní transakci uzel nevidí. Peněženka ji znovu neodeslala.");
        case "new_batch":return qsTr("Předchozí převody jsou potvrzené. Zadej částku k zabezpečení a připrav náhled další dávky.");
        case "confirmed":return qsTr("Dosavadní dávky jsou potvrzené. Další dávku musíš schválit samostatně.");
        case "paused":return qsTr("Změna soukromí pozastavila další odesílání.")
        case "stopped":return qsTr("Další odesílání bylo ukončeno. Již přijatou transakci síť stále může potvrdit.")
        case "waiting":return qsTr("Čekám na synchronizaci nebo způsobilý výstup. Žádné automatické odesílání neproběhne.")
        case "done":return qsTr("V rámci schváleného rozpočtu už další dávka neproběhne.")
        case "scanning":return qsTr("Kontroluji potvrzené postkvantové výstupy na vlastním uzlu…")
        default:return ""
        }
    }}
}
