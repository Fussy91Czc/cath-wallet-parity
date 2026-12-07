# CATH Wallet 1.0.27 – desktop PQ activation repair

7 December 2026 | Patch PQ-2026-12-07-01

**Android remains 1.0.26.** This release contains all five corrected desktop packages and the existing signed Android 1.0.26 for convenience. Android 1.0.27 has been built and signed but is held because emulator startup verification is incomplete.

## CZ
Windows x64, Debian 13, Ubuntu 22.04, AppImage a Debian 11 Legacy jsou aktualizovány na 1.0.27. Ověření existující zálohy pokračuje přímo k migraci; opakované stisknutí Zabezpečit ve stejné otevřené peněžence neotevírá znovu průvodce. Dočasné zamknutí zachová ověřený veřejný identifikátor; zamčená peněženka nesmí podepisovat. Po zavření nebo změně peněženky znovu ověřte stávající zálohu. Nevytvářejte nový klíč. Přidány přesné důvody nedostupné migrace, spuštění vlastního uzlu a korektní zpracování formátovaných částek. Převod stále vyžaduje souhlas s poplatkovým rozpočtem a zveřejněním částek. Štít je barevný pouze při potvrzených PQ prostředcích. Zachovejte původní data a zálohu.

## EN
Five desktop packages updated to 1.0.27. Continue directly after authenticating the existing backup. Repeated Protect in the same open, verified wallet no longer reopens the wizard. Temporary privacy lock preserves the authenticated public identifier but never authorizes locked-wallet spending. Closing or switching still revokes the session proof. Explicit migration blockers, local node startup and exact normalization of grouped amounts. Explicit approval of the fee budget and public amount disclosure is required. A coloured shield represents confirmed PQ funds only. Keep the existing data and recovery files.

## DE
Fünf Desktop-Pakete auf 1.0.27 aktualisiert. Nach Prüfung der vorhandenen Sicherung direkt zur Migration. Erneutes Schützen in derselben geöffneten geprüften Wallet öffnet nicht nochmals den Sicherungsdialog. Vorübergehende Sperre behält den bestätigten öffentlichen Identifikator, erlaubt aber keine Zahlungen. Schließen oder Wechsel widerruft den Sitzungsnachweis. Konkrete Hindernisse, Start des eigenen Knotens und Normalisierung formatierter Beträge. Gebührenbudget und Offenlegung erfordern ausdrückliche Zustimmung. Farbiges Schild nur bei bestätigten PQ-Mitteln. Vorhandene Daten und Sicherungen behalten.

## Verification
- Debian 13: 34/34 suites plus three final package layout checks.
- Windows: 9/9 suites; final archive version and layout tests at 320, 390 and 1180 pixels.
- Debian 11 compatibility build: 10/10 suites; three packaged distributions tested for dependencies, layout and media plugins. Ubuntu 22.04 was not independently booted.
- 109/109 real GUI and native harness checks on an isolated early-activation network, including existing backup, repeat Protect, exact localized balance, canonical confirmation, restart/reorg and actual coloured shield. No production funds used.
- Android 1.0.27 is not included. First emulator upgrade accepted, but process did not remain running; further emulator checks failed. Android 1.0.26 remains the published version.

Native 1.2.0 unchanged; public PQ consensus height 4657; staking height 10000. No consensus or genesis change. Private PQ remains research.
Wallet source commit: b2200dff91b432862abdf6324451270887c96db5.
Original native build sources 8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03. Build using CATH_WALLET_PQ_MAINNET_CANDIDATE=ON, CATH_WALLET_PQ_MAINNET_RELEASE=ON and CATH_PQ_RELEASE_HEIGHT=4657. Source archive contains desktop and Android code; not every QA fixture.

[Detailed PQ patch record](PQ-PATCH-1.0.27.md)
