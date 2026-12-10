# CATH Wallet — stav vydání 1.0.38

## Veřejné balíčky

Android, Windows a Linux 1.0.38 pro Ubuntu 22.04, Debian 13, AppImage a Debian 11 Legacy jsou dostupné na oficiálním LAJKTO webu a v aktualizačním kanálu peněženky. GitHub zrcadlení používá samostatné workflow s kontrolou přesných zdrojů, dokladů a veřejných souborů; skutečný výsledek je vidět v [GitHub vydáních](https://github.com/Fussy91Czc/cath-wallet-parity/releases) a [bězích workflow](https://github.com/Fussy91Czc/cath-wallet-parity/actions).

| Platforma | Veřejně nabízená verze | Doklady |
|---|---|---|
| Android ARM64 | **1.0.38** | [Manifest](android-preview-manifest.json) · [Poznámky CZ/EN/DE](../../Android-1.0.38-Release-Notes.md) |
| Ubuntu 22.04 DEB | **1.0.38** | [Linux manifest](linux-preview-manifest.json) · [Poznámky CZ/EN/DE](../../Linux-1.0.38-Release-Notes.md) |
| Linux AppImage | **1.0.38** | [Linux manifest](linux-preview-manifest.json) |
| Debian 11 Legacy | **1.0.38** | [Linux manifest](linux-preview-manifest.json) |
| Windows x64 | **1.0.38** preview | [Windows manifest](windows-preview-manifest.json) · [Poznámky CZ/EN/DE](../../Windows-1.0.38-Release-Notes.md) |
| Debian 13 | **1.0.38** | [Samostatné ověření](linux-build/debian13-review/qualification.json) · [Linux manifest](linux-preview-manifest.json) |

[Oficiální aktualizátor a stažení](https://lajkto.eu/cath/mainnet/) · [Konečný přehled změn](PATCHLOG.md)

## Přehled a postkvantová migrace

Kompaktní přehled ukazuje celkem, běžné prostředky, aktuálně ověřenou částku běžných prostředků k odeslání a zabezpečené PQ prostředky. Malý štít označuje ověřené PQ prostředky. Podrobnosti, záloha a údržba jsou v Nastavení.

Při obnovování lze ponechat poslední společně ověřenou dvojici běžných a PQ prostředků. Obě části patří ke stejnému ověření a stav je viditelně označen jako starší. Tato paměť se neukládá na disk a po zamknutí nebo změně peněženky, vlastníka či ověřeného uzlu se vymaže. Neověřený zůstatek není nula. Peněžní částky se nepočítají přes JavaScriptová desetinná čísla. Tlačítko podrobností pouze otevře Nastavení.

Celý PQ plán se schvaluje jednou. Před schválením je vidět skutečný chráněný obnos, skutečné souhrnné poplatky, celkový odečet, počet transakcí a nezahrnutý zbytek. Výchozí upravitelný limit 5 CATH je souhrnný strop poplatků. Další transakce se odešle až po potvrzení předchozí. Zamknutí, zavření, přesun na pozadí nebo nejistý stav zastaví další odesílání; restart schválení neobnoví. Konsenzuální hranice 16 vstupů na transakci zůstává.

## Společný zdroj

- Zdroj sestavených programů: `828306a7cc193355b2cfb600d783cfec934a98b9`.
- Git strom GUI: `6be7db60695f673d9f50066cac1476d85d90c62b`.
- 625 sledovaných souborů GUI; manifest SHA-256 `a4d1b8fd96fb2c7dee6e9eb32881abe8f5882b0a16267ddfd10d5bd92c0370ef`.
- [Čerstvá regrese přehledu](regression-tests.json): 26 úspěšných kontrol řadiče a 14 kontrol QML, bez chyb a přeskočení. QML zahrnuje CS/EN/DE při šířkách 260, 300, 330 a 900 pixelů. Počty zahrnují přípravu a ukončení sad.
- [Úplná aplikace](application-integration.json): úspěšná kompilace, linkování a skutečný izolovaný režim zachycení rozvržení při šířce 390 pixelů, bez QML chyb.

## Android — sestavení a skutečná aktualizace

Balíček `eu.lajkto.cathwallet`, verze 1.0.38, kód 138, ARM64. APK má 47 128 753 bajtů a SHA-256 `2627b4d1300d39b70bdfdb4b4df3779b5107687aa93b0af2d2e32b8e81ef7bb2`. Původní certifikát vydavatele má SHA-256 `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`.

- [Sestavení a podpis](android-build.json): všech 11 dokončených kroků prošlo, zdrojový snímek i obsah APK při podpisu zůstaly nezměněné. Uzel, peněženkový RPC a dvě kryptografické knihovny jsou bitově shodné s veřejnou 1.0.37.
- [Aktualizace 1.0.37 → 1.0.38](release-install-gate.json): 7/7 kontrol přesného podepsaného APK, zachovaná identita aplikace, šifrovaná peněženka, heslo, adresa a kontakt. GUI bylo odemčeno. Šlo o prázdnou testovací peněženku na emulátoru Android 15 se zablokovaným odchozím provozem hosta Android.
- [Vizuální kontrola skutečně nainstalovaných verzí](installed-ui-review.json): správná čísla verzí, odemčená navigace a nový kompaktní přehled jsou viditelné. Ve staré i nové verzi zůstávají stejné diagonální grafické artefakty emulátoru. Toto není potvrzení bezchybného vykreslení na fyzickém telefonu.
- Fyzický telefon a celý průchod HTTP stažením uvnitř Android aplikace nebyly znovu testovány. [Skutečný parser aktualizačních kanálů](shipping-feed-verification.json) ověřil živý web v CS/EN/DE.
- [Zveřejnění APK](publication-receipt.json) dokládá velikost a SHA-256 celého souboru staženého přes veřejné HTTPS.

Izolovaná migrace se dvěma uzly a 33 kontrolami patří k [předchozí 1.0.37](../1.0.37/funded-e2e-result.json). Pro nezměněný Android runtime zůstává zděděným dokladem; nevydává se za nový placený test 1.0.38.

## Linux — přesné archivy a aktualizace

[Manifest Linux balíčků](linux-preview-manifest.json) připíná čtyři konečné archivy, oba profily GUI, nově sestavený odpovídající RPC a původní doklady. [Sestavení GUI](linux-build/gui-build-receipt.json) i [nativního RPC](linux-build/native-build-receipt.json) skončilo úspěšně; nejvyšší požadovaná verze GLIBC je 2.30. RPC používá stejný patch celého plánu jako 1.0.37 a zachovává mainnet i PQ výšku 4657.

[Nezávislé ověření archivů Ubuntu 22.04, Debian 11 Legacy a AppImage](linux-packages/serialized/verification.json) porovnalo skutečně serializované soubory s veřejnými balíčky 1.0.34. Změnily se pouze GUI, RPC a aktuální README v CS/EN/DE. Ostatní soubory, odkazy, vlastníci a oprávnění zůstaly zachované. Kód AppImage spouštěče se nezměnil; vložený kontrolní otisk byl přepočítán a nezávisle ověřen. [Aktuální přibalený popis](linux-package-README.md) nahrazuje zastaralé tvrzení, že mainnet PQ není aktivní.

[Konečná kvalifikace těchto tří balíčků](linux-upgrade-qa/qualification-final.json) dokládá skutečné přechody z veřejné 1.0.34 na konečné archivy 1.0.38. Staré GUI vybralo správný balíček přes izolovaný TLS přípravek. Stažené bajty odpovídaly přesnému archivu, proběhla instalace nebo výměna a zůstaly zachované šifrované klíče, jejich inode, adresa, kontakt i původní heslo. Nové GUI se odemklo a zůstalo běžet. Nový RPC zaregistroval metodu celého plánu a odmítl neplatný prázdný požadavek.

[Konečná vizuální kontrola](linux-upgrade-qa/visual-review-final.json) váže skutečně prohlédnuté snímky nabídky aktualizace a odemčeného přehledu na konečné archivy a doklady přechodu. Po opravě přibalené dokumentace vznikly totožné snímky, jejichž shoda je doložená hashem. Neověřené offline částky jsou správně pomlčky se stavem ověřování. Původní runtime doklady obsahují historické `visual_review: pending`; dokončení dokládá tento pozdější záznam.

AppImage bylo ověřeno rozbalením a spuštěním; FUSE se nezkoušelo. Testy použily prázdné syntetické peněženky a loopback síť. Nešlo o převod skutečných prostředků ani nový financovaný test desktopové migrace. [Konečné veřejné stažení všech čtyř balíčků](linux-publication-final-receipt.json) a [živý aktualizační kanál všech šesti platforem](linux-shipping-feed-final-verification.json) jsou ověřené samostatně.

## Debian 13 — nový balíček a obnovený kanál

[Samostatná kvalifikace](linux-build/debian13-review/qualification.json) váže nový DEB o 59 900 892 bajtech se SHA-256 `d8ae9423b03325290e2bb748941993c84f628041880623a05f8643233dbb604b` na přesné sestavení a 11 původních dokladů. Používá stejné ověřené GUI, nový RPC a přibalené Qt jako Ubuntu 22.04; aktualizovaný README je v CS/EN/DE. Původní označený RPC se neobnovoval ani nespouštěl.

Skutečná instalace a přechod proběhly v samostatném Debianu 13 s GLIBC 2.41. Výchozím bodem byl veřejný přibalený Linux 1.0.34 nainstalovaný do této izolované instance, nikoli dřívější pozastavený Debian13 balíček. Staré GUI vybralo přesný nový Debian13 DEB, celý jej stáhlo, instalace zachovala šifrované klíče a jejich inode, adresu, kontakt i původní heslo. Nové GUI se odemklo; skutečné snímky nabídky a odemčeného přehledu prošly přímou vizuální kontrolou. Test použil prázdnou syntetickou peněženku a uzavřenou loopback síť.

[Defender](linux-build/debian13-review/defender-rpc-scan.json) prověřil přesný nový RPC bez nálezu při zapnuté běžné ochraně a signaturách 1.465.30.0. [ClamAV RPC](linux-build/debian13-review/clamav-rpc-scan.json) i [celého DEB](linux-build/debian13-review/clamav-deb-scan.json) skončil bez nálezu s ověřenými podpisy databází. Jde o výsledky pro konkrétní bajty a verze skenerů; nepředstavují univerzální záruku. Finální [doklad publikace](linux-publication-final-receipt.json) potvrzuje obnovení Debian13 kanálu, nezměněné původní tři balíčky a pouze připojený čtvrtý řádek kontrolních součtů.

## Windows — veřejné preview a rozsah ověření

[Veřejný ZIP a manifest](windows-preview-manifest.json) připíná 123 236 914 bajtů a SHA-256 `5c24c4e3ab934a63705917aefc70647656771e6ed95517c12340f099abb6d8fa`. Balíček obsahuje společný zdroj 1.0.38, čerstvě sestavený odpovídající RPC pro celý migrační plán, aktuální README v CS/EN/DE a aktuální přehled změn. Starší verzované texty jsou výslovně historické.

[Kvalifikace](windows-qa/windows-138-qualification.json) zahrnuje deset sad komponent, skutečnou úplnou aplikaci v izolovaném režimu zachycení rozvržení s vizuální kontrolou a skutečný offline přechod RPC 1.0.31 → 1.0.38 se zachováním testovací peněženky, hesla, adresy, kontaktu a klíčů. Původní 20sekundový limit jedné UI sady vypršel; nezměněná sada prošla při opakování za 7,41 sekundy. Defender přesné nové bajty neoznačil a ochrany zůstaly zapnuté.

ZIP je nepodepsaný. Běžná aktualizace GUI přes prohlížeč, Mark-of-the-Web a Shell nebyla ověřena. Test rozvržení a offline RPC přechod se nevydávají za tento celý průchod. [Poznámky CZ/EN/DE](../../Windows-1.0.38-Release-Notes.md) popisují přesné meze preview. Veřejný updater nyní nabízí 1.0.38 také Windows; [skutečný shipping parser](linux-shipping-feed-final-verification.json) ověřil všech šest podporovaných kanálů a prázdný nepodporovaný kanál v CS/EN/DE.

## GitHub a meze vydání

Workflow stáhne přesný již ověřený balíček z oficiálního webu, zkontroluje jeho velikost i SHA-256, původní doklady a shodu zdrojů. Poté vytvoří nový tag a veřejné preview a ověří digest všech nahraných příloh. Nepřepisuje existující tagy ani balíčky a nemění společné stabilní vydání 1.0.27.

Soukromá PQ migrace a společná platba z běžného a PQ zůstatku nejsou touto úpravou dokončené. Zdrojový `wallet/android/PATCHLOG.md` zůstává historickou součástí přesného sestavovacího snímku; konečný popis změn je v [PATCHLOG.md](PATCHLOG.md). Doklad `published: false` v záznamu sestavení označuje stav před následným zveřejněním.

## Dodatečné desktopové a webové ověření, 10. 12. 2026

Provozovatel potvrdil úspěšný test Androidu 1.0.38 na svém zařízení; jde o uživatelské potvrzení, nikoli nově vytvořený automatizovaný test. Windows i Linux prošly dodatečným izolovaným spuštěním rozvržení při šířkách 390, 900 a 1100 px (3/3 každá platforma). Zveřejněné šestiplatformové balíčky zůstaly bitově beze změny. Tři hlavní stránky CATH v CS/EN/DE nově rozlišují aktuální 1.0.38 preview od historické stabilní 1.0.27 a veřejný HTTPS obsah odpovídá přesným kontrolním součtům.

[Úplný audit parity, odlišností a katalogů](Desktop-and-site-parity-20261210.md) · [Windows doplňkový test](windows-layout-parity-20261210.json) · [Linux doplňkový test](linux-layout-parity-20261210.json) · [Doklad publikace tří hlavních stránek](site-publication-20261210.json).

**Nevydávat za totožnou instalaci:** Android umí ověřenou instalaci v aplikaci, zatímco desktop nyní otevře oficiální balíček pro ruční instalaci. Windows nemá Authenticode a běžný interaktivní upgrade v prohlížeči nebyl dotestován. Soukromá PQ migrace a společná platba z obou typů zůstatků jsou stále nedokončené.
