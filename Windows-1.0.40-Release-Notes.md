# CATH Wallet 1.0.40 — Windows x64

## CZ

Oprava obnovy postkvantové migrace ze společného zdroje 1.0.40. Potvrzený počet transakcí se znovu ověří proti blockchainu a čekající převod v poolu se zobrazí samostatně. Jiná platba či staking schválený uložený plán bezpečně pozastaví místo jeho vymazání. Po odemčení použijte **Pokračovat ve schváleném plánu**. Neukládané plány z 1.0.38 nelze obnovit; zbývající prostředky vyžadují nový jednorázový souhlas. Nativní RPC, genesis, konsenzus ani staking se nemění.

V Nastavení zvolte **Zkontrolovat aktualizace**, otevřete oficiální stažení, ověřte SHA-256 a zálohu, zavřete peněženku a použijte celý nový ZIP. Zachovejte původní datovou složku. Desktopový aktualizátor nabídne stažení, nikoli tichou instalaci. Balíček nemá podpis Authenticode.

Ověřeno: 48/48 regresních kontrol řadiče migrace včetně 38 dávek a restartů, 5/5 vybraných CTest sad, další testy QML, žurnálu a přehledu. Izolovaný offline RPC test 1.0.38 → 1.0.40 zachoval klíče, heslo, adresu a kontakt; nové GUI prošlo testem rozvržení. Původních devět neúspěšných kontrol používalo unixové příznaky oprávnění na NTFS. Opravený test kontroluje skutečný DACL a odmítá oprávnění nepovolaných osob ke čtení či změně obsahu souboru; všech 48 kontrol následně prošlo. Produkční binárky se při opravě testu nezměnily. Windows Defender neoznačil prověřené binárky, ochrana zůstala zapnutá. Celý běžný interaktivní Windows upgrade přes prohlížeč, SmartScreen a Shell nebyl ověřen. Testy nepoužívaly skutečné prostředky.

## EN

The common 1.0.40 PQ migration repair rechecks canonical confirmation progress, shows pending pool transactions separately and safely pauses the original approved plan during another payment or staking operation instead of deleting it. Unlock and select **Continue the approved plan**. Missing unsaved 1.0.38 plans cannot be reconstructed; remaining funds need a fresh single approval. Native RPC and chain rules remain unchanged.

Check for updates in Settings, open the official download, verify SHA-256 and your backup, close the wallet and use the complete new ZIP while retaining wallet data. Desktop updates open a download rather than silently installing. No Authenticode signature.

48/48 controller checks, including 38 batches and restarts, and 5/5 targeted CTest suites passed. Offline RPC upgrade preserved the synthetic wallet keys, password, address and contact; exact packaged GUI layout passed. Nine original tests used Unix permission flags on NTFS; the corrected test inspects actual Windows DACLs and rejects nonprivileged access to file contents or modification. All 48 passed with unchanged production binaries. Defender reported no detections for the scanned binaries while protection remained enabled. The complete interactive Windows browser/SmartScreen/Shell upgrade and funded migration were not tested.

## DE

Die gemeinsame PQ-Korrektur 1.0.40 prüft bestätigte Transaktionen erneut und zeigt im Pool wartende Transaktionen separat. Andere Zahlungen oder Staking pausieren den genehmigten Plan sicher, statt ihn zu löschen. Nach Entsperrung **Genehmigten Plan fortsetzen** wählen. Nicht gespeicherte Pläne aus 1.0.38 sind nicht rekonstruierbar; der Rest benötigt eine neue einmalige Bestätigung. Native RPC und Blockchain-Regeln bleiben unverändert.

In Einstellungen nach Updates suchen, offiziellen Download öffnen, SHA-256 und Sicherung prüfen, Wallet schließen und das vollständige neue ZIP verwenden. Ursprüngliche Wallet-Daten behalten. Desktop-Updates öffnen den Download; keine stille Installation. Kein Authenticode.

48/48 Controller-Prüfungen einschließlich 38 Teilzahlungen und Neustarts sowie 5/5 ausgewählte CTest-Suiten bestanden. Isolierter Offline-RPC-Übergang erhielt Test-Schlüssel, Passwort, Adresse und Kontakt; GUI-Layout geprüft. Neun ursprüngliche Prüfungen verwendeten Unix-Berechtigungsbits unter NTFS. Die korrigierte Prüfung kontrolliert echte Windows-DACLs und verweigert unbefugten Zugriff auf Dateiinhalte oder Änderungen. Alle 48 Prüfungen bestanden mit unveränderten Produktionsbinärdateien. Defender meldete für die geprüften Binärdateien keinen Fund; Schutz blieb aktiv. Vollständiges interaktives Windows-Update über Browser/SmartScreen/Shell und Migration mit realem Guthaben nicht geprüft.

## Package identity

Source: 1ec28b3da019fe2a5653c4b36ce132670911c026 (PR #31). Original qualified 1.0.38 native RPC bytes preserved. Windows-specific ACL test corrected separately; no production code or binary modification. Private PQ and combined regular/PQ spending remain incomplete.

- CATH-Wallet-1.0.40-Windows-x64.zip: 119752736 bytes; SHA-256 `cdb2237b52b49c33afc2b036bada13eb94e74647e48d19f67ad63922f77ede12`.
- GUI SHA-256: `74ece429c4f618706d9454390b0462b3080143f966ab2a03c5db86daeae711f1`.
- Native RPC SHA-256: `c83c2a2f1273ea4ea5e729dd3fa7fde9495a113afb7eda0073889c3cf15917d7`.

[Official downloads](https://lajkto.eu/cath/mainnet/) · [Release evidence](https://github.com/Fussy91Czc/cath-wallet-parity/tree/main/wallet-releases/1.0.40)