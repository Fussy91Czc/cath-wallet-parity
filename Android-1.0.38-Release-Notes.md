# CATH Wallet 1.0.38 — Android ARM64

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

## Verification

- Fresh balance-snapshot controller: 26 passed, no failures or skips.
- Fresh overview QML: 14 passed, no failures or skips, including CS/EN/DE at
  260, 300, 330 and 900 pixels. Counts include test setup and cleanup.
- Full application compiled and linked. Its actual isolated 390-pixel layout
  capture completed successfully, with no QML errors in the retained log.
- Android build, package, signing and signature verification passed all 11
  stages. Original publisher certificate and unchanged APK entries verified.
- Actual signed Android 1.0.37 → 1.0.38 upgrade passed all 7 checks with
  controller exit 0. The installed package, encrypted wallet bytes and inode,
  original password, address and contact were preserved; GUI unlock passed.
- Root directly reviewed the original installed screenshots. Both show the
  expected version and unlocked navigation; 1.0.38 shows the compact overview.
  Both baseline and candidate have the same diagonal emulator GPU artifacts.
  This is not a clean-rendering or physical-device qualification.
- The test used an empty synthetic wallet on an Android 15 emulator with guest
  network egress blocked. Physical-device rendering and the complete in-app
  HTTP download flow were not retested. No real wallet or funds were used.
- All four embedded native components are byte-identical to public 1.0.37.
  Its isolated funded two-node migration test (33 checks) is retained as
  inherited evidence; it is not claimed as a new 1.0.38 funded test.

## Artifact

Package: eu.lajkto.cathwallet. Version: 1.0.38. Version code: 138.
APK size: 47,128,753 bytes.
SHA-256: 2627b4d1300d39b70bdfdb4b4df3779b5107687aa93b0af2d2e32b8e81ef7bb2
Publisher certificate SHA-256:
d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb
Source: 828306a7cc193355b2cfb600d783cfec934a98b9.

## Distribution

[Official APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.38.apk) · [Checksums](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.38-SHA256SUMS.txt) · [Release evidence and platform status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.38/STATUS.md)

This is the Android ARM64 release. Per-platform availability and evidence are
listed in the linked status document. GitHub mirroring is separate from the
official update channel; the common stable 1.0.27 release remains unchanged.
