# CATH Wallet 1.0.38 — Linux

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

## Linux packages

Ubuntu 22.04 DEB, Debian 11 Legacy TAR.GZ, Linux AppImage and Debian 13 DEB.
The whole-plan migration controller requires the included compatible native
wallet RPC. The compact GUI and matching runtime are distributed together.

## Verification

Both GUI profiles and the matching whole-plan native RPC were rebuilt with a
maximum GLIBC requirement of 2.30. Independent serialized-package verification
passed for all three exact archives. The only payload changes from public
1.0.34 are the GUI, wallet RPC and current README in CS/EN/DE. Other files,
links, ownership and permissions were retained; AppImage runtime code is
unchanged and its embedded digest was recomputed and independently verified.

The final exact archives passed actual public 1.0.34 → 1.0.38 upgrade checks
in isolated Ubuntu 22.04 and Debian 11 environments. The old GUI selected the
correct channel through an isolated TLS fixture, complete downloaded bytes
matched the package, and installation/replacement preserved the encrypted key
bytes and inode, address, contact and original password. The new GUI unlocked
and remained running. The rebuilt RPC registered the whole-plan method and
rejected an empty invalid request.

Original update-offer and unlocked-overview screenshots were visually inspected.
The final documentation-only repack regenerated identical screenshot bytes,
which the final review binds to the new archive and upgrade receipt hashes.
Unknown offline balances correctly show dashes and the verifying state.

AppImage was extracted and run; FUSE mounting was not exercised. Tests used
empty synthetic wallets and loopback networking. No real funds were sent and
no new funded migration was claimed for these desktop packages.
The original runtime receipts say visual review was pending at creation; the
later final visual-review receipt supplies that completed check.
### Debian 13

Debian 13 now has a separately qualified DEB with bundled Qt, the same verified
GUI and newly rebuilt whole-plan RPC. Its exact RPC passed Defender with
real-time protection enabled. ClamAV checked that RPC and the complete final
DEB without a detection; signature databases were verified. No sample was
submitted, no quarantine item was restored and no protection was disabled.
These are observations for the recorded bytes and scanner versions.

The actual update ran on a fresh isolated Debian 13 / GLIBC 2.41 environment,
starting from the public bundled Linux 1.0.34 package. The old quarantined
Debian 13 RPC was not executed. The old GUI selected the correct Debian 13 URL,
the complete download matched the final DEB, normal dpkg installation passed,
and the original synthetic-wallet password, address, contact and exact key
bytes/inode survived. The new GUI unlocked and its original screenshots were
visually reviewed. The new plan endpoint was registered and rejected an empty
invalid request. No funded migration was sent in this Debian 13 qualification.

**CZ:** Debian 13 má vlastní ověřený DEB s přibaleným Qt a novým RPC. Prošlo
vlastní prověření i skutečná izolovaná aktualizace; na odpověď Microsoftu se
nečekalo. Původní karanténovaný program se při testu nepoužil.

**DE:** Debian 13 erhält ein separat geprüftes DEB mit enthaltenem Qt und neu
gebauter RPC. Eigene Scanner- und tatsächliche isolierte Aktualisierungstests
sind abgeschlossen; auf Microsoft wurde nicht gewartet. Die frühere Datei aus
der Quarantäne wurde nicht ausgeführt.

## Artifact identity

Source: 828306a7cc193355b2cfb600d783cfec934a98b9.
GUI tree: 6be7db60695f673d9f50066cac1476d85d90c62b.
- CATH-Wallet-1.0.38-Ubuntu22.04-amd64.deb — 59896620 bytes; SHA-256 `8fa47ab782107275f7bbfb83e3b0567de233e54129ffde341da367107be361c9`.
- CATH-Wallet-1.0.38-Linux-Legacy-Debian11-x86_64.tar.gz — 88315118 bytes; SHA-256 `bda01d3cd6ed64e71dd2becefe50470683ef71bb773d7d7ede0bf8f87677fbd0`.
- CATH-Wallet-1.0.38-Linux-x86_64.AppImage — 88054264 bytes; SHA-256 `037081dc65b0734a487c6cf6dcfdd2f5dfb09afaf54858fa4614192320355486`.

- CATH-Wallet-1.0.38-Debian13-amd64.deb — 59900892 bytes; SHA-256 `d8ae9423b03325290e2bb748941993c84f628041880623a05f8643233dbb604b`.

Native wallet RPC SHA-256: `57940035c7388eb24704cc2fa132739f4c9cfdb0138f8b3a468f2126ba32aca5`.
Current packaged README (CS/EN/DE) SHA-256: `9a7dab6cdeb6b8800db6292499463236e13d91e16d6fd40b406f11b99b200ca8`.

## Distribution

[Official downloads](https://lajkto.eu/cath/mainnet/) · [Linux SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.38-Linux-SHA256SUMS.txt) · [Release evidence and platform status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.38/STATUS.md)

GitHub publishes a separate Linux preview with these four packages, checksum
file and license. The common stable 1.0.27 release remains unchanged.
