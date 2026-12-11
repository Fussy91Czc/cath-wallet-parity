# CATH Wallet 1.0.39 · aktuální Android a stav ostatních platforem

## Veřejné vydání

Podepsaný Android ARM64 **1.0.39** (versionCode 139) je od 11. prosince 2026 veřejně dostupný a oficiální aktualizátor jej nabízí v CS, EN a DE. Windows x64, Ubuntu 22.04 DEB, Debian 13 DEB, Debian 11 Legacy TAR.GZ a Linux AppImage nadále používají samostatně ověřené veřejné balíčky **1.0.38**. Společné stabilní GitHub vydání zůstává historické **1.0.27**.

- [Aktuální Android APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.39.apk) · 47 149 233 bajtů.
- SHA-256: `58f3d3948771ca95b57ee9cfb26daafa8c5f5e4dcc31e1d96de117ccc5b1bb9e`.
- Stejný původní certifikát: `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`.
- [Změny česky, anglicky a německy](../../Android-1.0.39-Release-Notes.md) · [Přímé oficiální stažení](https://lajkto.eu/cath/mainnet/).
- Zdroj opravy: `1465df0b57cd97e79a0e8ca3217cc773fc1c9740`, [sloučené PR #28](https://github.com/Fussy91Czc/cath-wallet-parity/pull/28), hlavní kód od `3482b4d87c1f6a26edee19b451cae66a1c9b6239`.
- Samostatný GitHub binary preview **zatím není vytvořený**; zdrojový kód, testy a tyto doklady jsou veřejné. Toto není odkaz na neexistující release.

## Co se opravilo

1. Verze 1.0.38 zahazovala schválený plán při přepnutí Androidu mimo aktivní stav. Nyní se po jednorázovém ověření podpisu **před prvním odesláním** atomicky uloží přesné podepsané transakce, výše schválených poplatků a veřejné identifikátory vstupů do privátních dat stejné peněženky. Seed a privátní klíče se nevytvářejí ani neukládají nově.
2. Po uspání, zamknutí nebo restartu se uživatel vrátí do **stejné** odemčené peněženky a zvolí **Pokračovat ve schváleném plánu**. Nativní spend podpis, původní adresa, genesis, PQ owner, plán a potvrzené předchozí převody se znovu ověří. Nejasný odeslaný převod se neposílá naslepo znovu.
3. Potvrzený hotový plán se uzavře, ale pokud požadovaná částka nebyla do připravených transakcí zahrnutá celá, peněženka to výslovně označí jako **částečný plán**. Zbytek vyžaduje nový souhlas.
4. Výška aktivace veřejné PQ ochrany 4657, vlastní genesis, klíče, staking od bloku 10000 i pravidlo nejvýše 16 vstupů na jednu migrační transakci zůstaly nezměněny.

**Meze:** Starší 1.0.38 **neukládala** budoucí dávky, nelze je tedy zpětně obnovit. Zbylé prostředky je nutné po upgradu zahrnout do jednoho nového výslovně schváleného plánu. Uspání Androidu ani bezpečnostní zamknutí **neznamená nepřetržitý automatický background provoz**: po návratu je dostupné bezpečné obnovení bez opakovaného schvalování každé dávky. Soukromá PQ a smíšené výplaty z běžného a PQ zůstatku se touto verzí nedokončují.

## Testy a přesné doklady

- [Ověřené sestavení a podpis APK](android-build.json): 11/11 kroků, podpis v2/v3, totožné čtyři nativní knihovny s 1.0.38, přesná identita 626 zdrojových souborů.
- [Regrese řadiče migrace](regression-tests.json): **46 úspěšných testů** včetně 30 dávek a dvou úplných restartů, bez dvojitého odeslání; [historický žurnál](regression-tests.json) **13 úspěšných, 1 přeskočený** test (simulace plného disku).
- [Celá aplikace Linux Qt](layout-qualification.json): sestavena, 3/3 izolovaných offscreen rozvržení 390/900/1100 px bez chyb QML.
- [Skutečná instalace Androidu 1.0.38 → 1.0.39](release-install-gate.json): **7/7 úspěšných kontrol** na Android 15 emulátoru, původní certifikát, data šifrované testovací peněženky, heslo, adresa a kontakt zachovány, odemčení GUI prošlo. Odchozí internet v hostovaném Androidu byl zablokován.
- [Doklad publikace a aktualizátoru](publication-receipt.json): celých 47 149 233 bajtů a SHA-256 přes veřejné HTTPS, správná nejnovější 1.0.39 pro CS/EN/DE.

Neproběhl test se skutečnými prostředky uživatele ani na fyzickém telefonu s 1.0.39. Tato verze dědí kompatibilitu nativní vrstvy testovanou v minulém izolovaném dvouuzlovém testu 1.0.37, **nevydává** jej za nový funded test 1.0.39. Neproběhlo ani úplné stažení přes systémové Android aktualizační UI; ověřené jsou podpis, přesný artefakt, instalace přes stávající APK, odemčení a veřejný update feed. [Desktopová kvalifikace 1.0.38](../1.0.38/STATUS.md) zůstává oddělená.
