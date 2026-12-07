# CATH PQ-2026-12-07-01 — Wallet 1.0.27

Status: all six wallet platforms 1.0.27 verified and published on the official download host. The final Android 15 emulator test passed the in-place update and two startups; the GitHub mirror uses the reviewed full release manifest.

## CZ — Důležitá oprava postkvantové ochrany
- Po autentizaci existující šifrované zálohy lze přímo pokračovat k ochraně mincí. Tlačítko Zabezpečit ve stejné otevřené peněžence znovu nevyžaduje již ověřený soubor.
- Dočasné zamknutí stejné otevřené peněženky uchová ověřený veřejný identifikátor; zamčená peněženka nesmí podepisovat nebo převádět. Zavření či změna peněženky nadále ruší důkaz aktuální relace. Nezakládejte nový klíč kvůli opětovnému ověření.
- Přidány konkrétní důvody nedostupné migrace a spuštění/synchronizace vlastního uzlu. Kopírované české částky s oddělovači se převedou na přesný kanonický formát. Rozpočet poplatků a zveřejnění částek vyžadují výslovný souhlas.
- Barevný štít znamená ověřené potvrzené PQ prostředky. Pouhá záloha nebo aktivní konsenzus neznamená migraci mincí.

## EN — Important post-quantum protection repair
- Continue from authenticated existing backup to migration; repeated Protect in the same open, verified wallet no longer reopens recovery.
- Temporary privacy lock preserves the authenticated public identifier for the same open wallet but cannot authorize spending while locked. Closing or switching revokes the session proof. Reuse the original recovery file.
- Explicit migration blockers, local node startup/synchronization and exact normalized grouped amounts. Fee budget and public amount disclosure still require explicit approval.
- A coloured shield represents confirmed PQ funds, not just backup verification or active consensus.

## DE — Wichtige Korrektur des Postquanten-Schutzes
- Nach Prüfung der vorhandenen Sicherung direkt zur Migration. Erneutes Schützen in derselben geöffneten, geprüften Wallet öffnet nicht nochmals den Sicherungsdialog.
- Vorübergehende Sperre behält den bestätigten öffentlichen Identifikator derselben geöffneten Wallet; im gesperrten Zustand keine Zahlungen. Schließen oder Wechsel widerruft den Sitzungsnachweis. Vorhandene Sicherung wiederverwenden.
- Konkrete Hindernisse der Migration, Start/Synchronisierung des eigenen Knotens und genaue Normalisierung formatierter Beträge. Gebührenbudget und Offenlegung erfordern ausdrückliche Zustimmung.
- Farbiges Schild nur bei bestätigten PQ-Mitteln, nicht bereits bei Sicherungsprüfung oder aktivem Konsens.

## Verification and release status
- Wallet source commit: `b2200dff91b432862abdf6324451270887c96db5`.
- Linux production-profile regression: 34/34 suites passed.
- Separate isolated early-activation network: 94 GUI + 15 native harness checks passed, including original encrypted backup, repeat Protect, exact localized balance, explicit approval, crash recovery, canonical confirmation, coloured shield, and reopening after a reorg. No production funds used.
- Android 1.0.27 (versionCode 127): signed with the original certificate; all three native modules unchanged from 1.0.26. Earlier startup and emulator readiness checks failed; final repeat test passed the in-place 1.0.26 to 1.0.27 update, retained original installation timestamp, and two startups with empty crash buffers. Physical-device migration remains unverified.
- All five desktop packages rebuilt from the same corrected source. Windows 9/9 suites and final ZIP startup/layout; Debian 13 34/34 suites and final DEB layout checks; Debian 11 10/10 suites and compatibility package dependency/layout/media checks. Ubuntu 22.04 was not independently booted.
- Production CATH Native 1.2.0 public PQ consensus height 4657; staking remains at 10000. No new genesis, no balance reissuance, no silent migration, no consensus change in this wallet patch. Private PQ remains research.

Official releases: https://lajkto.eu/cath/ and https://github.com/Fussy91Czc/cath-wallet-parity/releases
