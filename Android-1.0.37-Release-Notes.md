# CATH Wallet 1.0.37 — Android ARM64

## CZ
Zadejte částku k zabezpečení, připravte celý plán a schvalte jej jednou.
Před schválením se zobrazí skutečná částka pod PQ ochranou, součet poplatků,
celkový odečet, počet transakcí a nezahrnutý zbytek. Jednotlivé transakce
respektují konsenzuální limit 16 vstupů. Další transakce následuje až po
potvrzení předchozí. Zamknutí, zavření, přepnutí aplikace na pozadí nebo
nejasný stav zastaví další odesílání. Po restartu se plán automaticky neobnoví.
Limit 5 CATH je výchozí upravitelný souhrnný strop, nikoli účtovaný poplatek.

## EN
Prepare and review the entire PQ migration plan and approve it once.
The review displays the exact protected principal, total actual fees, debit,
transaction count and any unallocated remainder. Transactions retain the
16-input consensus bound. Sending continues only after prior confirmation,
and stops on locking, closing, backgrounding or an uncertain state.
Restart never automatically resumes a plan. The configurable default
5 CATH aggregate fee ceiling is not a charge.

## DE
Den gesamten PQ-Migrationsplan vorbereiten, prüfen und einmal bestätigen.
Die Vorschau zeigt den geschützten Betrag, die tatsächlichen Gesamtgebühren,
die Abbuchung, die Anzahl der Transaktionen und einen nicht zugeordneten Rest.
Die Konsensgrenze von 16 Eingängen bleibt unverändert. Weitere Transaktionen
folgen erst nach Bestätigung der vorherigen. Sperren, Schließen, Wechsel in
den Hintergrund oder ein unklarer Zustand stoppt weiteres Senden.
Nach einem Neustart wird der Plan nicht automatisch fortgesetzt.
Das einstellbare Gesamtlimit von 5 CATH ist keine automatisch berechnete Gebühr.

## Verification
- 42 migration-controller checks and 13 journal checks passed; one existing
  disk-full journal test was skipped.
- CS/EN/DE narrow-screen QML tests passed.
- Native Linux and ARM64 wallet RPC linked successfully.
- Isolated funded two-node migration: 33 checks passed; 20 inputs in two
  transactions, 4,000 CATH source, 3,999.89880320 CATH protected, 0.10119680 CATH
  total fee, zero unallocated remainder. The test used a distinct QA genesis.
- Original publisher certificate, APK signatures and ZIP alignment verified.
- Embedded node and cryptographic libraries unchanged from 1.0.36.
- Upgrade qualification: 7/7 checks passed on Android 15 emulator, using the exact signed APK
  with adb install -r over public 1.0.36. Original application identity,
  encrypted wallet, password, address and contact preserved; GUI unlock passed.
  Physical-device test and actual in-app HTTP download flow were not repeated.
- Original .36 and .37 overview screenshots were visually reviewed: version and unlocked navigation are visible, with the same diagonal emulator rendering artifacts in both. This does not qualify physical-device rendering.
- The unchanged shipping update selector passed all seven channels on the live official page in CS/EN/DE. Windows remains 1.0.31, Linux remains 1.0.34, Debian 13 remains held.
- No production funds or real wallet keys used for QA.

## Artifact
Package: eu.lajkto.cathwallet. Version code: 137.
APK size: 47,112,369 bytes.
SHA-256: 0cc5a71feda702aa5aec912577176de51092ad9ce39dd95b97f5a2a5b607301d
Publisher certificate SHA-256:
d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb
Source: 15ebd0f2cc4e15848db4ed60a166a5db1e70b67c


## Distribution
[Official APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.37.apk) · [Checksums](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.37-SHA256SUMS.txt) · [Release evidence and platform status](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.37/STATUS.md)

This release is Android-only. Windows and Linux packages with the whole-plan feature are not yet published. The GitHub mirror does not alter the official update channel or the stable cross-platform 1.0.27 release.
