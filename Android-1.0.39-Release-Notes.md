# CATH Wallet 1.0.39 — oprava obnovy PQ migrace / PQ migration recovery / Wiederaufnahme der PQ-Migration

## CZ

Opravená chyba verze 1.0.38: při uspání telefonu nebo přepnutí aplikace na pozadí se ztratil celý ještě nedokončený plán migrace, i když již odeslané jednotlivé transakce byly platné a potvrzené.

1. Připrav celou částku zbývajících běžných prostředků, zkontroluj skutečné částky, celkový poplatek a případný zbytek. Celý plán schval **jednou**.
2. Peněženka bezpečně a atomicky uloží přesně schválené podepsané transakce do lokálních dat původní peněženky. Neukládá nový seed ani privátní klíč.
3. Po uspání, zamknutí nebo novém spuštění peněženku znovu odemkni a zvol **Pokračovat ve schváleném plánu**. Není potřeba znovu schvalovat každou dávku ani vytvářet nový PQ klíč.
4. Peněženka znovu ověří podpis plánu, stejnou adresu, vlastníka, síť a historii potvrzených transakcí. Nikdy automaticky neopakuje nejasné odeslání. Pokračuje pouze již schválenými transakcemi.
5. Dokončený plán odstraní z lokálního úložiště. Pokud v něm nebyla celá požadovaná částka, **jasně oznámí nezahrnutý zbytek**. Ten vyžaduje samostatný souhlas.

**Důležité:** 1.0.38 neskladovala budoucí dávky. Pro zbylé prostředky tedy po upgradu na 1.0.39 musíš jednou schválit nový plán. Uspání telefonu neznamená, že aplikace bude po celou noc neomezeně podepisovat a posílat platby. Po návratu a odemčení použij tlačítko Pokračovat ve schváleném plánu; ruční opakované schvalování každé dávky není nutné.

Stav ochráněných prostředků ukazuje blockchain, nikoli odhad dle přehledu. Neodinstalovávej původní peněženku, nemaž její data a neobnovuj ani nevytvářej nový genesis nebo zakladatelské mince.

## EN

1.0.38 incorrectly discarded the entire unsent approved PQ migration plan when Android suspended, backgrounded or locked the app.

1. Prepare and review the complete remaining-funds plan and approve it **once**.
2. The wallet atomically persists the original exact signed transactions in its private wallet data. No seed or new private key is created.
3. After suspension, locking or restart, unlock the same wallet and tap **Continue the approved plan**. Every batch does not need another approval.
4. The wallet verifies the original wallet, owner, mainnet, spend-key-signed plan and confirmed blockchain history before continuing. It never blindly repeats an uncertain relay.
5. Full completion clears the saved plan. A remainder not covered by the signed plan is explicitly disclosed and requires separate consent.

Existing 1.0.38 abandoned plans cannot be reconstructed: their future signed batches were never persisted, so the remaining funds require a fresh single whole-plan approval after upgrading. Sleep does not guarantee uninterrupted Android background processing; the explicit safe resume action remains necessary after lock or restart.

## DE

Version 1.0.38 verwarf bisher nicht gesendete, bereits genehmigte PQ-Migrationstransaktionen beim Standby oder Sperren.

1. Den gesamten Plan für das Restguthaben prüfen und **einmal** genehmigen.
2. Die Wallet speichert die exakt signierten Transaktionen atomar und geschützt, ohne neue Seed-Wörter oder private Schlüssel.
3. Nach Standby, Sperren oder Neustart dieselbe Wallet entsperren und **Genehmigten Plan fortsetzen** wählen. Keine einzelne Teilzahlung muss erneut genehmigt werden.
4. Vor der Fortsetzung werden Wallet-Identität, Mainnet, signierter Plan und bestätigte Blockchain-Historie neu geprüft. Ungewisse Sendungen werden nicht blind wiederholt.
5. Nach vollständiger Bestätigung wird der Plan entfernt. Ein nicht enthaltener Rest wird deutlich ausgewiesen und braucht eine neue Zustimmung.

Nicht mehr vorhandene Pläne aus 1.0.38 müssen einmal neu erstellt und genehmigt werden, da die alten zukünftigen signierten Transaktionen nie gespeichert wurden. Android-Standby garantiert keinen unterbrechungsfreien Hintergrundbetrieb. Nach dem Entsperren ist die sichere Fortsetzen-Aktion verfügbar.

## Verification

- Exact code source: GitHub commit 1465df0b57cd97e79a0e8ca3217cc773fc1c9740.
- Original CATH mainnet, genesis, staking schedule and 16-input consensus bound remain unchanged.
- Qt migration mock: 46 tests passed, zero failed, including 30 signed batches, two complete controller process restarts and zero duplicate relays.
- Existing journal: 13 tests passed, 1 ENOSPC simulation skipped.
- Full real Qt Linux 1.0.39 app compiled and linked; 390/900/1100 px offscreen layouts passed.
- Native Android ARM64 wallet RPC and all other native APK libraries are byte-identical to public 1.0.38.
- Original Android signing certificate preserved, APK signed with v2/v3 and payload verified.
- In-place Android 1.0.38 → 1.0.39 install: 7/7 checks passed on Android 15 emulator, using the exact signed APK with adb install -r over public 1.0.38. The original app identity, encrypted wallet, password, address and contact were preserved; GUI unlock passed. Physical-device testing of 1.0.39 and the full in-app HTTPS download/installer flow have not been repeated.
- No production wallet, funds, seed, private key or blockchain node was modified during testing.

## Package

Android ARM64 · eu.lajkto.cathwallet · versionName 1.0.39 · versionCode 139
Bytes: 47,149,233
SHA-256: 58f3d3948771ca95b57ee9cfb26daafa8c5f5e4dcc31e1d96de117ccc5b1bb9e
Publisher certificate SHA-256:
d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb

[Official downloads](https://lajkto.eu/cath/mainnet/) · [Direct signed APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.39.apk) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.39-SHA256SUMS.txt)
