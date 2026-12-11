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
    property bool planDetailsOpen: false
    readonly property string entrySession: info.entrySession || info.owner
    function resetEntry() {
        source.text = ""
        fee.text = "5.00"
        disclosure.checked = false
        feeOptionsOpen = false
        planDetailsOpen = false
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
    Body {text: qsTr("Částka této migrace bude veřejně viditelná v blockchainu. Celý připravený plán schválíš jednou. Kontrola potvrzení sama nic neodesílá.")}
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
        visible: text.length>0 && info.planRunning !== true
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
    Body {
        objectName: "pqMigrationSavedPlanCorrupt"
        visible: info.savedPlanCorrupt === true
        font.bold: true
        text: qsTr("Uložený migrační plán nelze bezpečně načíst. Nevytvářej nový klíč ani novou peněženku. Další převody byly zablokovány.")
    }
    Body {
        objectName: "pqMigrationSavedPlanInfo"
        visible: info.savedPlanAvailable === true && !info.planActive
        font.bold: true
        text: qsTr("Uložený schválený plán: %1 transakcí. Před pokračováním znovu ověřím podpis, dřívější bloky a zůstatek. Nemusíš schvalovat každou dávku.").arg(info.savedPlanCount)
    }
    Action {
        objectName: "pqMigrationResumePlan"
        visible: info.savedPlanAvailable === true && !info.planActive
        enabled: info.canResumePlan === true
        text: qsTr("Pokračovat ve schváleném plánu")
        onClicked: controller.resumeApprovedPlan()
    }
    Action {
        objectName: "pqMigrationDiscardSavedPlan"
        visible: info.savedPlanAvailable === true && !info.planActive
        enabled: !info.busy
        text: qsTr("Zrušit zbývající plán")
        onClicked: controller.cancelPlan()
    }
    Action {
        objectName: "pqMigrationStartNewBatch"
        visible: info.approved && !info.planActive && info.newBatch !== true && !info.hasDraft
        enabled: info.activationHeight > 0 && !info.busy && info.canStartNewBatch === true
        text: qsTr("Připravit další plán zabezpečení")
        onClicked: {
            disclosure.checked = false
            if (!panel.reuseCancelledEntry) panel.resetEntry()
            panel.reuseCancelledEntry = false
            controller.startNewBatch()
        }
    }
    Body {
        objectName: "pqMigrationContinuationInfo"
        visible: info.approved && !info.planActive && !info.hasDraft
        text: info.newBatch === true
            ? qsTr("Zadej, kolik chceš zabezpečit. Před odesláním uvidíš přesnou částku celého připraveného plánu a skutečné poplatky.")
            : qsTr("Pokračování nejprve zkontroluje předchozí převody a otevře přípravu nového plánu. Nic neodešle.")
    }
    readonly property bool preparingNew: !info.planActive && !info.hasDraft &&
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
        text: qsTr("Každá transakce má nejvýše 16 vstupů. Celý schválený plán se bezpečně ukládá. Po uspání nebo zamknutí lze navázat bez opakovaného schvalování každé dávky. Další převod následuje až po ověření předchozího.")
    }
    Body {
        objectName: "pqMigrationFeeSummary"
        visible: panel.preparingNew
        text: qsTr("Celkový limit síťových poplatků: %1 CATH. Přesný součet se ukáže v náhledu.").arg(fee.text.trim().length > 0 ? fee.text : "—")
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
        text: qsTr("Maximální součet poplatků za celý plán (CATH)")
    }
    BookField {
        id:fee;objectName:"pqMigrationFee";Layout.fillWidth:true
        visible:panel.preparingNew && panel.feeOptionsOpen
        text:"5.00"
        Accessible.name: feeLabel.text
        Accessible.description: feeHelp.text
        inputMethodHints:Qt.ImhFormattedNumbersOnly
    }
    Body {
        id: feeHelp
        objectName: "pqMigrationFeeHelp"
        visible: panel.preparingNew && panel.feeOptionsOpen
        text: qsTr("Tohle není částka převodu. Jde o celkový ochranný limit, nikoli odhad. Výchozích 5 CATH není automaticky účtovaný poplatek.")
    }
    CheckBox {
        id:disclosure;objectName:"pqMigrationDisclosure";Layout.fillWidth:true;visible:panel.preparingNew
        text:qsTr("Rozumím, že částky transakcí celého plánu budou veřejné.")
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
        objectName:"pqMigrationPreview";visible:panel.preparingNew;text:qsTr("Připravit celý plán bez odeslání")
        enabled:info.activationHeight > 0 && info.canPreview && disclosure.checked
        onClicked:{panel.reuseCancelledEntry=false;controller.previewPlan(source.text,fee.text,disclosure.checked);disclosure.checked=false}
    }
    Body {visible:info.planning === true;text:qsTr("Připravuji plán. Zatím připravené transakce: %1").arg(info.planCount)}
    Action {visible:info.planning === true;text:qsTr("Zrušit přípravu plánu");onClicked:controller.cancelPlan()}
    Body {objectName:"pqMigrationPlanCount";visible:info.planReview === true;font.bold:true;text:qsTr("Počet transakcí: %1").arg(info.planCount)}
    Body {objectName:"pqMigrationReviewRequested";visible:info.hasDraft && !info.planRunning;text:visible?qsTr("Zadaná částka včetně poplatků: %1 CATH").arg(info.planReview?info.planRequested:info.maxSource):""}
    Body {objectName:"pqMigrationReviewPrincipal";visible:info.hasDraft && !info.planRunning;font.bold:true;text:visible?(info.planReview?qsTr("Celkem zabezpečíš: %1 CATH").arg(info.planPrincipal):qsTr("V této dávce zabezpečíš: %1 CATH").arg(info.principal)):""}
    Body {objectName:"pqMigrationReviewFee";visible:info.hasDraft && !info.planRunning;text:visible?(info.planReview?qsTr("Celkové skutečné poplatky: %1 CATH").arg(info.planFee):qsTr("Skutečný síťový poplatek: %1 CATH").arg(info.fee)):""}
    Body {objectName:"pqMigrationReviewDebit";visible:info.hasDraft && !info.planRunning;font.bold:true;text:visible?(info.planReview?qsTr("Celkový odečet: %1 CATH").arg(info.planDebit):qsTr("Celkem se z běžného zůstatku odečte: %1 CATH").arg(info.debit)):""}
    Body {
        objectName:"pqMigrationReviewPartial"
        visible:info.hasDraft && !info.planRunning && (info.planReview ? info.planUnused!=="0.00000000" : info.partialBatch === true)
        text:visible?(info.planReview?qsTr("Nezahrnutý zbytek: %1 CATH. Tento zbytek není schválen k odeslání.").arg(info.planUnused):qsTr("Tato dávka převede jen část. Ze zadané částky zbývá %1 CATH pro případné další dávky. Nyní je neodesíláš.").arg(info.unusedAmount)):""
    }
    Body {visible:info.planReview === true;wrapMode:Text.WrapAnywhere;text:qsTr("Cílový klíč všech transakcí: %1").arg(info.owner)}
    Action {visible:info.planReview === true;text:panel.planDetailsOpen?qsTr("Skrýt jednotlivé transakce"):qsTr("Zobrazit jednotlivé transakce");onClicked:panel.planDetailsOpen=!panel.planDetailsOpen}
    Repeater {
        model:info.planReview === true && panel.planDetailsOpen ? info.planParts : []
        Body {
            required property var modelData
            required property int index
            wrapMode:Text.WrapAnywhere
            text:qsTr("Transakce %1: ochrana %2 CATH, poplatek %3 CATH, vstupy %4. ID: %5").arg(index+1).arg(modelData.principal).arg(modelData.fee).arg(modelData.inputs).arg(modelData.txid)
        }
    }
    Body {visible:info.hasDraft && !info.planActive;wrapMode:Text.WrapAnywhere;text:visible?qsTr("Cílový klíč %1 · ID transakce %2").arg(info.owner).arg(info.txid):""}
    Action {objectName:"pqMigrationApprove";visible:info.hasDraft && !info.planRunning;enabled:info.activationHeight > 0 && info.canApprove;text:info.planReview?qsTr("Schválit celý plán a zahájit převody"):qsTr("Schválit a odeslat jen tuto dávku");onClicked:controller.approve()}
    Action {objectName:"pqMigrationCancel";visible:info.hasDraft && !info.planRunning;text:qsTr("Zrušit bez odeslání");onClicked:{panel.reuseCancelledEntry=true;panel.planDetailsOpen=false;disclosure.checked=false;controller.discardPreview()}}
    Body {
        objectName: "pqMigrationPlanProgress"
        visible: info.planRunning === true && info.planProgressKnown === true
        font.bold: true
        text: qsTr("Potvrzené transakce plánu: %1 / %2").arg(info.planConfirmed).arg(info.planCount)
    }
    Body {
        objectName: "pqMigrationPlanChecking"
        visible: info.planRunning === true && info.planProgressKnown !== true
        text: qsTr("Ověřuji skutečný počet potvrzených transakcí. Při kontrole se počítadlo nenuluje.")
    }
    Body {
        objectName: "pqMigrationPendingIndex"
        visible: info.planRunning === true && info.planPending > 0 &&
                 (info.state === "submitted" || info.state === "pool")
        text: qsTr("Transakce %1 z %2 čeká na potvrzení v bloku.").arg(info.planPending).arg(info.planCount)
    }
    Body {visible:info.planRunning === true;text:qsTr("Schváleno k zabezpečení: %1 CATH. Celkové poplatky plánu: %2 CATH.").arg(info.planPrincipal).arg(info.planFee)}
    Body {visible:info.planRunning === true;text:qsTr("Po potvrzení každé transakce pokračuji na další dávku. Uspání nebo zamknutí neschová schválený plán; po odemčení jej lze bezpečně obnovit.")}
    Action {visible:info.planRunning === true;text:qsTr("Zastavit zbývající plán");onClicked:controller.cancelPlan()}
    Body {objectName:"pqMigrationLastTxid";visible:info.lastTxid.length>0;wrapMode:Text.WrapAnywhere;text:visible?qsTr("Poslední uložené ID transakce: %1").arg(info.lastTxid):""}
    Action {objectName:"pqMigrationRefresh";visible:info.approved && !info.planActive;enabled:!info.busy && !info.hasDraft && info.canReadStatus;text:qsTr("Zkontrolovat potvrzení");onClicked:controller.refreshStatus()}
    Action {objectName:"pqMigrationStop";visible:info.approved && !info.planActive && (!info.stopped || info.stopFailed || info.newBatch === true);text:qsTr("Ukončit další odesílání");onClicked:{panel.resetEntry();controller.stop()}}
    Body {visible:info.stopped && info.newBatch !== true;text:info.stopFailed ? qsTr("Odesílání bylo ihned zablokováno, ale trvalé zastavení se nepodařilo uložit. Zkus zastavení znovu.") : qsTr("Další odesílání bylo ukončeno. Již přijatou transakci síť stále může potvrdit.")}
    Body {visible:info.completed.length>0;text:qsTr("Potvrzené migrované prostředky: %1 CATH.").arg(info.completed)}
    Body {objectName:"pqMigrationStatus";text:{
        switch(info.state){
        case "plan_waiting":return qsTr("Uzel právě přijal nový blok. Znovu ověřuji předchozí převody bez odesílání.")
        case "plan_resumed":return qsTr("Podepsaný plán byl obnoven. Znovu ověřuji bloky; nevytvářím nové převody ani poplatky.")
        case "plan_paused":return qsTr("Plán je bezpečně pozastavený kvůli jiné operaci. Schválené dávky zůstávají uložené. Po dokončení jiné operace použij Pokračovat ve schváleném plánu.")
        case "plan_corrupt":return qsTr("Uložený plán nejde bezpečně přečíst nebo vymazat. Další odesílání je zablokováno.")
        case "plan_partial":return qsTr("Všechny potvrzené transakce schváleného plánu jsou hotové, ale zbývající část zadané částky nebyla součástí plánu. Pro ni je nutné schválit nový plán.")
        case "plan_error":return qsTr("Plán nelze bezpečně připravit nebo dokončit. Další transakce se neodešlou.")
        case "plan_cancelled":return qsTr("Další odesílání plánu bylo zastaveno. Již přijaté transakce může síť potvrdit.")
        case "plan_done":return qsTr("Všechny transakce schváleného plánu jsou potvrzené. Uložený plán byl bezpečně uzavřen.")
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
        case "new_batch":return qsTr("Předchozí převody jsou potvrzené. Zadej částku k zabezpečení a připrav náhled celého plánu.");
        case "confirmed":return qsTr("Dosavadní transakce jsou potvrzené. Pro zbývající prostředky lze připravit nový plán.");
        case "paused":return qsTr("Změna soukromí pozastavila další odesílání.")
        case "stopped":return qsTr("Další odesílání bylo ukončeno. Již přijatou transakci síť stále může potvrdit.")
        case "waiting":return qsTr("Čekám na synchronizaci nebo způsobilý výstup. Žádné automatické odesílání neproběhne.")
        case "done":return qsTr("V rámci schváleného rozpočtu už další dávka neproběhne.")
        case "scanning":return qsTr("Kontroluji potvrzené postkvantové výstupy na vlastním uzlu…")
        default:return ""
        }
    }}
}
