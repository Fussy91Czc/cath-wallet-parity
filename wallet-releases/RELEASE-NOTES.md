# CATH Wallet 1.0.27 | PQ-2026-12-07-01

7 December 2026. All six wallet platforms, including Android ARM64, are updated to 1.0.27.

CZ: Důležitá oprava opakovaného průvodce zálohou a zablokované migrace. Ověř existující zálohu a pokračuj k ochraně mincí. Dočasné zamknutí stejné otevřené peněženky nezahodí ověřený veřejný identifikátor; zamčená peněženka nesmí převádět. Zavření nebo změna peněženky vyžaduje opětovné ověření existující zálohy. Zobrazení konkrétní překážky, start vlastního uzlu a korektní zpracování částek. Veřejná migrace vyžaduje výslovný souhlas s poplatky a zveřejněním částek. Barevný štít znamená potvrzené PQ prostředky. Nevytvářej další klíč kvůli ověření; zachovej zálohy a původní data.

EN: Fix repeated recovery prompts and disabled migration controls. Continue after authenticating the existing backup. Temporary privacy lock preserves the verified public identifier for the same open wallet but cannot authorize spending. Closing or switching revokes the session proof. Explicit readiness, local node startup and normalized amounts. Public migration requires explicit fee-budget and disclosure approval. A coloured shield represents confirmed PQ funds. Retain the original data and recovery files.

DE: Korrektur wiederholter Sicherungsdialoge und blockierter Migration. Nach Prüfung der vorhandenen Sicherung direkt zum Schutz der Coins. Vorübergehende Sperre behält den bestätigten öffentlichen Identifikator derselben geöffneten Wallet; keine Zahlungen im gesperrten Zustand. Schließen oder Wechsel widerruft den Sitzungsnachweis. Konkrete Statusmeldungen, Start des eigenen Knotens und Normalisierung der Beträge. Gebührenbudget und Offenlegung erfordern ausdrückliche Zustimmung. Farbiges Schild nur bei bestätigten PQ-Mitteln. Vorhandene Daten und Sicherungen behalten.

Verification: Linux 34/34 suites; Windows 9/9; Debian 11 10/10; 109/109 real GUI/native checks on a separate isolated early-activation network, including actual confirmed migration and coloured shield. Android 15 emulator accepted an in-place 1.0.26 to 1.0.27 update, retained the original install timestamp and passed two successive startups with empty crash buffers. Earlier emulator startup/readiness tests failed; the final repeat test passed. Physical phone and actual user's recovery/migration remain unverified. Ubuntu 22.04 compatibility package tested in Debian 11, not independently booted.

Android original certificate and native modules unchanged. Wallet source b2200dff91b432862abdf6324451270887c96db5. Native 1.2.0 unchanged; public PQ height 4657; staking height 10000. No new genesis or reissued coins. Private PQ remains research.

[Detailed PQ patch record](PQ-PATCH-1.0.27.md)
