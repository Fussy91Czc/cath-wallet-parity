# CATH Wallet 1.0.38 — Windows x64

## Česky

Přehled ukazuje celkem, běžné prostředky, běžnou částku k odeslání a zabezpečené
PQ prostředky. Při aktualizaci může zůstat poslední společně ověřený součet,
označený „Naposledy ověřeno · aktualizuji…“. Podrobnosti, záloha a údržba jsou
v Nastavení. Šedý štít při ověřování sám o sobě neznamená ztrátu prostředků.

„Zabezpečit“ připraví celý plán převodu pod PQ ochranu. Před schválením uvidíš
skutečnou chráněnou částku, součet skutečných poplatků, celkový odečet, počet
transakcí a nezahrnutý zbytek. Výchozí upravitelných 5 CATH je souhrnný limit
poplatků, nikoli účtovaný poplatek. Další transakce čeká na potvrzení předchozí.
Zamknutí, zavření, pozadí nebo nejistý stav zastaví další odesílání; restart
souhlas automaticky neobnoví.

Balík obsahuje odpovídající nové nativní RPC pro celý plán. Veřejná PQ pravidla
hlavní sítě jsou aktivovaná od bloku 4657; staking zůstává od 10000. Původní
blockchain, genesis, klíče a adresy zůstávají. Ověřená záloha sama nechrání
dosavadní mince; chráněné prostředky se potvrdí až převodem v bloku.

Před výměnou aplikaci zavři a zachovej své zálohy i datovou složku. Použij celý
balík, ne pouze nový GUI soubor. Tento balík je bez Authenticode podpisu.
Normální grafická aktualizace přes stažení a Windows Shell není touto
komponentovou zkouškou doložena; dřívější veřejná verze 1.0.31 narazila při
takové zkoušce na upozornění SmartScreen. Aktuální distribuční stav uvádí
oficiální stránka a doklady vydání níže.

## English

The compact Overview separates the total, ordinary balance, ordinary funds
available to send and confirmed PQ funds. A refresh may retain the last
jointly verified snapshot with an explicit historical label. Details, backup
and maintenance are in Settings.

Protect prepares the complete PQ migration plan. Review the actual protected
amount, total actual fees, total debit, transaction count and excluded
remainder before one approval. The editable default 5 CATH is an aggregate
fee cap, not the charged fee. Transactions advance only after confirmation
of the previous one. Locking, closing, backgrounding or an uncertain state
stops further sending; restart does not renew approval.

This package includes the matching whole-plan native RPC. Public mainnet PQ
activation remains 4657 and staking remains 10000. The existing chain,
genesis, keys and addresses are preserved. A verified backup alone does not
protect existing coins; the migration must be confirmed in a block.
Close the application and retain all backups and wallet data when replacing
the complete package. This binary has no Authenticode signature. Component
tests do not establish the normal browser-download/Shell/GUI upgrade path;
the prior public 1.0.31 startup test encountered a SmartScreen warning.
See the exact release status and evidence below.

## Deutsch

Die kompakte Übersicht trennt Gesamtguthaben, gewöhnliches Guthaben,
verfügbare gewöhnliche Mittel und bestätigte PQ-Mittel. Während einer
Aktualisierung kann der letzte gemeinsam geprüfte Stand mit eindeutiger
Kennzeichnung sichtbar bleiben. Details, Sicherung und Wartung befinden
sich in den Einstellungen.

„Absichern“ bereitet den gesamten PQ-Übertragungsplan vor. Vor einer
Bestätigung werden geschützter Betrag, tatsächliche Gesamtgebühren,
Gesamtabzug, Transaktionsanzahl und nicht erfasster Rest angezeigt.
Die anpassbaren 5 CATH sind eine gemeinsame Gebührenobergrenze und keine
berechnete Gebühr. Die nächste Transaktion wartet auf die Bestätigung der
vorherigen. Sperren, Schließen, Hintergrund oder ein unklarer Zustand
stoppen weitere Sendungen; ein Neustart erneuert keine Zustimmung.

Das Paket enthält die passende native RPC-Version für den gesamten Plan.
PQ bleibt im Mainnet ab Block 4657 und Staking ab 10000 aktiviert.
Blockchain, Genesis, Schlüssel und Adressen bleiben erhalten. Eine geprüfte
Sicherung allein schützt vorhandene Münzen nicht; die Übertragung muss in
einem Block bestätigt werden.
Vor dem Austausch die Anwendung schließen sowie Sicherungen und Walletdaten
behalten. Das gesamte Paket austauschen. Es besitzt keine Authenticode-Signatur.
Komponententests bestätigen den normalen Download-/Shell-/GUI-Updateablauf
nicht; beim früheren Starttest der öffentlichen 1.0.31 erschien SmartScreen.
Der genaue Veröffentlichungsstatus steht in den folgenden Nachweisen.

## Current documentation / aktuální dokumentace

- [Official download and update channels](https://lajkto.eu/cath/mainnet/)
- [Release status and evidence](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.38/STATUS.md)
- [Source repository](https://github.com/Fussy91Czc/cath-wallet-parity)
- PATCHLOG.md in this package describes 1.0.38.
- Files carrying older version numbers, including README-1.0.23.md,
  README-WINDOWS-1.0.31-QA.txt and RELEASE-1.0.26.txt, are historical records.
  Their former activation or publication status does not describe 1.0.38.
