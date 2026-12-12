# CATH Wallet 1.0.40 — Linux x64

## CZ

Oprava obnovy postkvantové migrace ze společného zdroje 1.0.40. Potvrzený počet transakcí se znovu ověří proti blockchainu; převod čekající v poolu je zobrazen zvlášť. Jiná platba či staking již nevymaže uložený schválený plán, pouze jej bezpečně pozastaví. Po odemčení použijte **Pokračovat ve schváleném plánu**. Starší 1.0.38 neukládala ještě neodeslané dávky; neexistující plán nelze obnovit, zbývající prostředky vyžadují nový jednorázový souhlas. Nemění se nativní RPC, genesis, konsenzus ani staking.

V Nastavení zvolte **Zkontrolovat aktualizace**, otevřete oficiální stažení a použijte celý balíček pro svůj systém. Před instalací zavřete peněženku, ověřte zálohu a ponechte původní datovou složku. DEB nainstalujte přes původní balíček; u TAR.GZ/AppImage nahraďte program, nikoli data. Desktopový aktualizátor otevře stažení, neinstaluje tiše.

Ověřeno: všechny čtyři varianty přešly ze skutečných veřejných balíčků 1.0.38 na přesné nové 1.0.40. Stará aplikace vybrala správný aktualizační kanál a otevřela URL v izolovaném TLS testu; kompletní soubor byl stažen a nainstalován nebo nahrazen. Zachovány byly šifrované klíče, heslo, adresa a kontakt. Nové GUI se odemklo. AppImage testováno v režimu extract-and-run, nikoli FUSE. Testovací peněženky byly prázdné; žádná skutečná transakce se neodeslala.

## EN

The common 1.0.40 repair rechecks canonical confirmed migration progress, displays a pending in-pool transaction separately and pauses rather than deleting the approved signed plan when another payment or staking operation starts. Unlock and select **Continue the approved plan**. Missing unsaved 1.0.38 plans cannot be reconstructed; remaining funds need a fresh single approval. Native RPC, genesis, consensus and staking remain unchanged.

Check for updates in Settings and open the official download. Close the wallet, verify your backup and preserve the original wallet data. Install the complete DEB over the existing package or replace the portable program, not the data. Desktop updates open the download and do not silently install.

All four exact 1.0.38 to 1.0.40 packages passed isolated upgrade tests: old GUI selected the correct package URL using a TLS fixture, full download and install/replacement, identical encrypted key bytes and identity, original password, address and contact, and new GUI unlock. AppImage extract-and-run only; FUSE was not tested. No funded migration or actual transaction relay was performed.

## DE

Die gemeinsame Korrektur 1.0.40 prüft den bestätigten PQ-Migrationsfortschritt erneut und zeigt eine im Pool wartende Transaktion separat. Andere Zahlungen oder Staking pausieren den genehmigten signierten Plan, statt ihn zu löschen. Nach Entsperrung **Genehmigten Plan fortsetzen** wählen. Nicht gespeicherte Pläne aus 1.0.38 sind nicht rekonstruierbar; der Rest benötigt eine neue einmalige Bestätigung. Native RPC, Genesis, Konsens und Staking bleiben unverändert.

In Einstellungen nach Updates suchen, den offiziellen Download öffnen, die Wallet schließen, Sicherung prüfen und ursprüngliche Daten behalten. Das vollständige DEB über das bisherige Paket installieren oder nur das portable Programm ersetzen. Desktop-Updates öffnen den Download; keine stille Installation.

Alle vier exakten Pakete bestanden den isolierten Übergang 1.0.38 → 1.0.40: korrekte Auswahl der URL durch die alte GUI, vollständiger TLS-Download, Installation/Austausch, unveränderte verschlüsselte Schlüssel, Passwort, Adresse und Kontakt sowie Entsperrung der neuen GUI. AppImage nur Extract-and-run, nicht FUSE. Kein Test mit realem Guthaben und keine echte Transaktion.

## Exact package identity

Source: 1ec28b3da019fe2a5653c4b36ce132670911c026 (PR #31). Both Linux GUI profiles built with GLIBC 2.30 compatibility. Original qualified 1.0.38 native RPC bytes preserved. Controller and journal regressions passed on Linux; 48 and 13 successful checks, one historical disk-full test skipped. Private PQ and combined regular/PQ spending remain incomplete.

- CATH-Wallet-1.0.40-Ubuntu22.04-amd64.deb: 71266420 bytes; SHA-256 `a4d56ae12aa10b4711021c50906525413a148c75ab636a72f28af9dd24a5561f`.
- CATH-Wallet-1.0.40-Debian13-amd64.deb: 71266468 bytes; SHA-256 `d31f2985934ae3f3a51a7a109edb396968401f1e5a6a01ef6fe8f4a5c6e6711a`.
- CATH-Wallet-1.0.40-Linux-Legacy-Debian11-x86_64.tar.gz: 89580098 bytes; SHA-256 `5d494634b9b9bd5913fe04f2127ada8dc83f7701b539d3145db92d8bc2da1ac6`.
- CATH-Wallet-1.0.40-Linux-x86_64.AppImage: 79915512 bytes; SHA-256 `d18918f7c2105c0a60f2d00dc364905c0b967e95376cf2973ad39f5f35059886`.

[Official downloads](https://lajkto.eu/cath/mainnet/) · [Release evidence](https://github.com/Fussy91Czc/cath-wallet-parity/tree/main/wallet-releases/1.0.40)