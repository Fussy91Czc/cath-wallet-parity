# CATH Wallet 1.0.40: oprava průběhu PQ migrace / PQ migration progress repair / PQ-Migrationsfortschritt

## CZ

Opravy zjištěné v reálném 38transakčním plánu po verzi Android 1.0.39:

- Po uspání nebo restartu se už nebude chybně zobrazovat **0/38**, pokud jsou některé transakce již potvrzené a poslední odeslaná teprve čeká v poolu. Řadič ověří každý skutečný blok a ještě jednou aktuální tip uzlu. Poté ukáže například **1/38 potvrzených, 2. transakce čeká v síti**. Během ověřování se místo nepravdivé nuly zobrazuje stav kontroly.
- Pokud do práce vstoupí jiná platba nebo staking, už se **nesmaže celý uložený schválený plán**. Plán se bezpečně pozastaví; po dokončení překážky lze obnovit původní plán bez opakovaného schvalování každé dávky. Nová transakce se neodešle při nejasném stavu nebo bez ověření dřívějších převodů.
- Funkce z 1.0.39 jsou zachované: přesně podepsané transakce, seznam vstupů a rozpočet jednoho schváleného plánu jsou v soukromých datech stejné peněženky. Uspání nebo restart nesmaže schválení. Stávající plán lze obnovit tlačítkem **Pokračovat ve schváleném plánu**.
- Nevytváří se nový seed, adresa ani genesis. Nemění se zůstatky, staking, konsenzus ani limit **16 vstupů na jednu migrační transakci**.

**Návod pro existující 1.0.39:** Nainstaluj novou verzi přímo přes současnou aplikaci, nic nemaž a neodinstalovávej. Pokud byl celý plán schválen v 1.0.39 a ještě existuje, po odemčení použij **Pokračovat ve schváleném plánu**. **Nevytvářej druhý plán a nepoužívej Zrušit zbývající plán.** Peněženka znovu ověří historii. Pro pokračování musí být původní peněženka odemčená; Android může přerušit dlouhou operaci, když je aplikace na pozadí nebo zařízení zamčené.

**Důležité omezení:** Převod 38 dávek trvá více bloků; aktualizace na 1.0.40 nepotvrdí síťové transakce sama. Počet potvrzených transakcí se mění pouze podle skutečného blockchainu. Mince přijaté nebo vytěžené až po přípravě plánu nemusí být v původním rozpočtu a vyžadují později nový schválený plán. Soukromá PQ a smíšené odesílání z běžného a PQ zůstatku se touto verzí nezavádějí.

## EN

- Fix verified progress after resuming an existing signed PQ migration: show the canonical confirmed prefix and the exact next in-pool transaction, not misleading 0/38. The pinned chain tip is checked again before the count is displayed. A separate checking state is shown while the scan is incomplete.
- Fix involuntary deletion of the signed plan when an unrelated wallet payment or staking action starts. Preserve the plan safely and allow explicit resume when the conflicting operation ends. Never resubmit an uncertain transaction without verification.
- Upgrade in-place over 1.0.39. Keep the existing wallet, password, contacts, keys and saved approved plan. Unlock and select **Continue the approved plan** if the operation was interrupted. Do not select Cancel remaining plan and do not create a second plan.
- Consensus, genesis, staking, 16-input cap, balances and cryptographic native runtime are unchanged.

**Limitations:** Android sleep/lock does not guarantee uninterrupted background processing, so manual safe resume may be required. Thirty-eight transactions require blockchain confirmations. New mining rewards or incoming deposits after approval are outside the already signed budget and may require a separate future plan. Private PQ and combined spending of both balance types remain incomplete.

## DE

- Die bestätigte Anzahl nach Wiederaufnahme wird anhand der realen Blockchain und des unveränderten kanonischen Tips geprüft. Statt falschem 0/38 werden die bestätigten Teilzahlungen und die nächste Transaktion im Pool angezeigt. Während der Prüfung erscheint ein eigener Prüfstatus.
- Eine andere Wallet-Zahlung oder Staking-Aktion löscht den genehmigten Plan nicht mehr unbeabsichtigt. Der Plan wird sicher pausiert und kann nach der anderen Operation wieder aufgenommen werden. Unklare Übertragungen werden nicht blind wiederholt.
- Version 1.0.39 direkt aktualisieren, nicht deinstallieren. Bestehende Adresse, Passwort, Kontakte, Schlüssel und genehmigter Plan bleiben erhalten. Nach dem Entsperren **Genehmigten Plan fortsetzen** wählen; nicht einen zweiten Plan erstellen oder den verbleibenden Plan abbrechen.
- Keine Änderung von Genesis, Konsens, Staking, 16-Eingänge-Grenze oder Guthaben.

**Grenzen:** Android-Standby und Sperren garantieren keinen unterbrechungsfreien Hintergrundbetrieb. 38 Transaktionen benötigen mehrere Blockbestätigungen. Neue Mining-Erträge oder eingehende Mittel nach der Genehmigung können außerhalb des alten Plans liegen. Private PQ und gemeinsame Ausgaben aus beiden Guthabenarten sind noch nicht fertig.

## Evidence and scope

- Source commit: 1ec28b3da019fe2a5653c4b36ce132670911c026.
- Exact Android ARM64 signed APK: versionName 1.0.40, versionCode 140, package eu.lajkto.cathwallet.
- APK SHA-256: 0e46b21349bd799a3876db0258a65685410121fe90f3d1beba910a325fb85293
- APK size: 47 153 329 bytes.
- Original publisher certificate SHA-256: d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb.
- Qt migration mock: 48 passed, including recovered 1/38 and next in pool, preserving exact signed journal on unrelated payment, and 38 approved batches with two restarts and no duplicate send.
- Existing journal: 13 passed, one pre-existing disk-full injection test skipped.
- Full Qt Linux app linked and 3 isolated layouts passed; PQ QML CS/EN/DE narrow-width tests passed.
- Native Android libraries are identical to the already qualified 1.0.39.
- Android 1.0.39 → 1.0.40 installed emulator check: **7/7 checks passed; 28/28 steps**, exact signed APK installed in-place on an isolated Android 15 emulator using adb install -r. The app identity, encrypted wallet file, original password, address and contact were preserved; GUI unlock and emulator cleanup passed. No physical phone, funded migration or complete in-app HTTPS installer flow was tested.
- No production wallet, private keys or funds were accessed. Real mainnet TX confirmations are read-only observations, not simulated funds transfer.

[Oficiální aktualizace](https://lajkto.eu/cath/mainnet/) · [APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.40.apk) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.40-SHA256SUMS.txt)