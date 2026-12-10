# CATH Wallet 1.0.38 — Windows

## CZ

Přehled peněženky nyní ukazuje celkový zůstatek, běžné prostředky a zabezpečené
PQ prostředky na jednom místě. Dlouhé vysvětlivky, informace o blocích a údržba
jsou v Nastavení. Malý štít označuje ověřené PQ prostředky; neprohlašuje ochranu
celého zůstatku. Částka dostupná k odeslání se zobrazuje pouze při aktuálním
ověření.

Během obnovování může zůstat vidět poslední společně ověřený součet s označením
„Naposledy ověřeno · aktualizuji…“. Jeho běžná i PQ část pocházejí ze stejného
ověření. Neznámý zůstatek není nahrazen nulou. Zamknutí nebo změna peněženky,
vlastníka či ověřeného uzlu tento dočasný přehled vymaže.

Převod pod PQ ochranu zachovává celý plán s jedním schválením z 1.0.37. Před
odesláním ukáže skutečný chráněný obnos, skutečné souhrnné poplatky, celkový
odečet, počet transakcí a nezahrnutý zbytek. Výchozí upravitelný limit 5 CATH je
strop všech poplatků plánu. Další transakce se odešle až po potvrzení předchozí.
Zamknutí, zavření, přesun na pozadí nebo nejistý stav zastaví další odesílání;
restart neobnoví schválení automaticky.

## EN

The wallet overview now presents the total, ordinary funds and protected PQ
funds together. Longer explanations, block information and maintenance are in
Settings. The small shield identifies verified PQ funds; it does not claim
that the entire balance is protected. The spendable ordinary amount is shown
only when currently verified.

While refreshing, the last jointly verified total may remain visible with a
historical/updating label. Both components belong to that same verification.
Unknown balances are not replaced with zero. Locking or changing the wallet,
owner or verified node clears the temporary display cache.

Whole-plan PQ migration from 1.0.37 is retained. Review the protected principal,
actual aggregate fees, total debit, transaction count and unallocated remainder
before approving once. The configurable default 5 CATH limit caps all plan fees.
Each next transaction waits for the previous confirmation. Locking, closing,
backgrounding or uncertain state stops further sending; restart never restores
approval automatically.

## DE

Die Übersicht zeigt jetzt den Gesamtbetrag, das normale Guthaben und die
geschützten PQ-Mittel zusammen. Ausführliche Erklärungen, Blockinformationen
und Wartungsfunktionen stehen in den Einstellungen. Das kleine Schild
kennzeichnet verifizierte PQ-Mittel; es bestätigt keinen Schutz des gesamten
Guthabens. Der verfügbare normale Betrag erscheint nur bei aktueller Prüfung.

Während der Aktualisierung kann die letzte gemeinsam geprüfte Summe mit einem
Hinweis auf den früheren Prüfstand sichtbar bleiben. Beide Teilbeträge stammen
aus derselben Prüfung. Unbekannte Beträge werden nicht durch Null ersetzt.
Sperren oder ein Wechsel von Wallet, Eigentümer oder geprüftem Knoten löscht
die vorübergehend angezeigten Werte.

Die PQ-Migration des gesamten Plans mit einmaliger Bestätigung aus 1.0.37
bleibt erhalten. Vor der Bestätigung werden geschützter Betrag, tatsächliche
Gesamtgebühren, Abbuchung, Transaktionsanzahl und nicht zugeordneter Rest
angezeigt. Das einstellbare Standardlimit von 5 CATH begrenzt alle Gebühren
des Plans. Die nächste Transaktion wartet auf die Bestätigung der vorherigen.
Sperren, Schließen, Wechsel in den Hintergrund oder ein unklarer Zustand
stoppt weiteres Senden. Ein Neustart stellt die Freigabe nicht wieder her.

## Windows package and verification

CATH-Wallet-1.0.38-Windows-x64.zip includes the compact GUI and the matching
whole-plan native wallet RPC. Use the complete extracted package. The current
README in Czech, English and German and the current PATCHLOG were updated;
older versioned notes are explicitly historical.

The GUI and native RPC were freshly compiled from the source identities below.
The final archive passed ZIP integrity, exact inventory, payload and dependency
checks. It retains all 178 notice/license files and every other baseline payload.
The only replacements from public 1.0.31 are the GUI, wallet RPC and PATCHLOG;
the current README is added. Both packaged version commands passed with only
the package and Windows system directories on the DLL search path.

Ten component suites passed ultimately. In the initial six-suite run, five
passed and the UI suite exceeded its fixed 20-second budget. The exact unchanged
UI test binary then passed in 7.41 seconds under a bounded 180-second budget.
Four additional suites covered the PQ badge, compact overview and whole-plan
migration. No source or CTest requirement was changed to obtain this result.

The exact final packaged GUI ran with its built-in --layout-test at width 1100,
offscreen QPA and software rendering. It exited successfully and produced
three screenshots. The Czech send and node screenshots were visually reviewed.
The separate QA registry remained unchanged, no QA wallet was created, and no
mining or node process started. This layout mode may request the public room
catalogue; it did not send wallet data or transactions.

An offline loopback RPC test created an empty synthetic wallet with the exact
public 1.0.31 runtime, then opened it with the final 1.0.38 runtime. The encrypted
key file retained its bytes and identity, address, contact, original password
and zero balance. The new whole-plan RPC method was present and refused a
closed-wallet request. No transaction was signed or sent.

A normal Windows Defender custom scan of the final GUI and wallet RPC returned
no matching detection with signatures 1.465.30.0. Antivirus and real-time
protection remained enabled; no protection setting changed and both binary
hashes remained identical. This result applies to those files and signatures.

## Preview limitations

The executables have no Authenticode signature. Browser download,
Mark-of-the-Web and ordinary Shell/SmartScreen launch were not tested. A
normal interactive GUI installation, unlocking or upgrade of an existing
wallet was not tested. The full application was exercised through its built-in
offscreen layout mode; data compatibility was checked with the separate
offline synthetic-wallet RPC test. The historical 1.0.31 browser warning is
not a finding against the new 1.0.38 files. No guarantee about a downloaded
copy passing every Windows reputation check is made.

## Artifact identity

Source commit: 828306a7cc193355b2cfb600d783cfec934a98b9.
Repository tree: 345b60db15b14f27040a6012ff080c7dd81ef918.
GUI tree: 6be7db60695f673d9f50066cac1476d85d90c62b (625 files).
Native base: 8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03, with the whole-plan
1.0.37 patch eb57edf74d27f343a3eb638ceb16aaff8e7cf335a7f3b0d49ef435bfdcf2e045.

- Package: CATH-Wallet-1.0.38-Windows-x64.zip, 123236914 bytes.
- Package SHA-256: `5c24c4e3ab934a63705917aefc70647656771e6ed95517c12340f099abb6d8fa`.
- GUI SHA-256: `96fdbb5c85256616a7cd2fdaf46744d3e820be6fe83dcb49948540e24a14fb26`.
- Wallet RPC SHA-256: `c83c2a2f1273ea4ea5e729dd3fa7fde9495a113afb7eda0073889c3cf15917d7`.

Mainnet PQ release height remains 4657 and staking height 10000. No chain,
genesis, real wallet or unrelated daemon payload was changed by this package.

## Distribution

[Official downloads](https://lajkto.eu/cath/mainnet/) · [Windows SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.38-Windows-SHA256SUMS.txt) · [Evidence and platform status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.38/STATUS.md)

GitHub mirrors these exact official bytes as a Windows preview with a checksum
file and license. The separate common stable 1.0.27 release remains unchanged.
The mirror workflow does not modify the official updater feed or execute the
package it downloads.
