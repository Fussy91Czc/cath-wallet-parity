# CATH Wallet 1.0.38 for Linux x86_64

## Čeština

Toto vydání používá původní hlavní síť CATH. Veřejná postkvantová pravidla platí od bloku 4657; plán stakingu od bloku 10000 se nemění.

Přehled ukazuje celkový ověřený zůstatek, běžné prostředky a potvrzené prostředky pod postkvantovou ochranou (PQ). Malý štít doplňuje částku. Podrobnosti, stav zálohy a údržba jsou v Nastavení. Během ověřování se zachová poslední společně ověřený údaj s označením aktualizace; neověřená částka se nevydává za nulu.

Převod pod PQ ochranu nyní připraví celý plán. Před schválením uvidíš skutečnou částku pod ochranou, celkové skutečné poplatky, počet transakcí a zbytek. Jedním potvrzením schválíš právě tento zobrazený plán. Jednotlivé transakce se odesílají postupně po potvrzení předchozí; omezení počtu vstupů v jedné transakci zůstává stejné. Uzamčení nebo ukončení peněženky zastaví další odesílání a restart je automaticky neobnoví. Ověřená záloha sama o sobě nepřevádí mince pod ochranu. Potvrzené PQ prostředky nejsou tvrzením o ochraně celého zůstatku.

Ubuntu 22.04: instaluj odpovídající DEB přes stávající aplikaci. Debian 11 a novější kompatibilní prostředí: použij celý archiv Legacy a spusť run-cath-wallet.sh. AppImage je přenosný balíček pro kompatibilní Linux x86_64. Balíčky zahrnují prostředí Qt a odpovídající nativní peněženkový RPC; aktualizuj celý balíček. Zachovej svůj profil, soubory peněženky a zálohu.

## English

This release uses the original CATH mainnet. Public post-quantum rules apply from block 4657; the staking schedule from block 10000 is unchanged.

The compact Overview shows the verified total, regular funds and confirmed post-quantum (PQ) funds with a small shield. Details, backup status and maintenance are in Settings. A refresh retains the last jointly verified snapshot with an updating label; an unverified amount is not displayed as zero.

PQ migration prepares a complete plan. Before approval, the wallet shows the actual protected amount, actual aggregate fees, transaction count and remaining funds. One approval authorizes exactly that displayed plan. Its transactions are sent sequentially after the preceding one confirms; the per-transaction input limit is unchanged. Locking or closing the wallet stops further sending; restarting does not resume it automatically. A verified backup alone does not migrate funds. Confirmed PQ funds do not mean that the entire balance is protected.

Ubuntu 22.04: install the matching DEB over the existing application. Debian 11: extract the complete Legacy archive and run run-cath-wallet.sh. AppImage is the portable option for compatible Linux x86_64 systems. Packages include Qt and the matching native wallet RPC; update the complete package. Keep your wallet profile, wallet files and backup.

## Deutsch

Diese Ausgabe verwendet das ursprüngliche CATH-Mainnet. Die öffentlichen Post-Quanten-Regeln gelten ab Block 4657; der Staking-Zeitplan ab Block 10000 bleibt unverändert.

Die kompakte Übersicht zeigt den verifizierten Gesamtbetrag, reguläre Mittel und bestätigte Post-Quanten-Mittel (PQ) mit einem kleinen Schild. Einzelheiten, Sicherungsstatus und Wartung befinden sich in den Einstellungen. Während der Aktualisierung bleibt der letzte gemeinsam verifizierte Stand mit einem Hinweis sichtbar; ein ungeprüfter Betrag wird nicht als null dargestellt.

Die PQ-Migration bereitet einen vollständigen Plan vor. Vor der Freigabe werden der tatsächlich geschützte Betrag, die tatsächlichen Gesamtgebühren, die Anzahl der Transaktionen und die verbleibenden Mittel angezeigt. Eine Bestätigung genehmigt genau diesen angezeigten Plan. Die Transaktionen werden nacheinander gesendet, jeweils nach Bestätigung der vorherigen; die Eingabegrenze pro Transaktion bleibt unverändert. Sperren oder Schließen der Wallet stoppt weiteres Senden. Ein Neustart setzt es nicht automatisch fort. Eine verifizierte Sicherung allein migriert keine Mittel. Bestätigte PQ-Mittel bedeuten nicht, dass der gesamte Saldo geschützt ist.

Ubuntu 22.04: das passende DEB über die vorhandene Anwendung installieren. Debian 11: das vollständige Legacy-Archiv entpacken und run-cath-wallet.sh starten. AppImage ist die portable Variante für kompatible Linux-x86_64-Systeme. Qt und die passende native Wallet-RPC sind enthalten; immer das vollständige Paket aktualisieren. Wallet-Profil, Wallet-Dateien und Sicherung behalten.

## Official sources / Oficiální zdroje / Offizielle Quellen

Downloads and release notes: https://lajkto.eu/cath/mainnet/
Source, release history and qualification evidence: https://github.com/Fussy91Czc/cath-wallet-parity

Other versioned RELEASE and ARCHIVE files describe historical releases. This README describes 1.0.38.
