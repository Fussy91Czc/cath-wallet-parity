# Android 1.0.33 → 1.0.34: skutečná aktualizace v aplikaci

Původní veřejná 1.0.33 našla a stáhla přesný podepsaný APK 1.0.34 vlastním aktualizátorem. DownloadManager dokončil stažení, aplikace ověřila kandidáta a běžný systémový instalátor provedl aktualizaci. Při aktualizaci nebylo použito `adb install-r`; ADB sloužilo pro počáteční instalaci veřejné .33 a obsluhu izolovaného testu.

## Co bylo ověřeno

- Balíček `eu.lajkto.cathwallet`, změna verze 1.0.33 / 133 na 1.0.34 / 134 a stejný původní podpisový certifikát.
- Stejné bajty staženého, uloženého a nainstalovaného APK.
- Zachované UID, datový adresář, čas první instalace a původní šifrovaný soubor klíčů.
- Stejná testovací adresa, syntetický kontakt a nulové prostředky.
- Otevření původním syntetickým heslem v nativní peněžence i přes běžné rozhraní aplikace.
- Skutečný návratový kód dokončeného řadiče 0 a úklid vlastní testovací instalace.

[Úplný záznam s nezávislou vizuální kontrolou](android-direct-update-qa.json) obsahuje přesné SHA-256 balíčků, obrázků a jednotlivé výsledky. [Podpisy a sestavení](android-build.json), [čtyři regrese migrace](regression-tests.json) a [původní evidence sestavení](evidence-index.json) jsou samostatné doklady. Soubory `.log` uvedené v původním indexu jsou beze změny v adresáři [logs](logs/); JSON soubory leží vedle indexu. Předchozí neúspěšné přípravné pokusy zůstávají uchované.

## Původní snímky

[Úplný archiv 145 původních dokladů](android-direct-update-raw.tar.gz), [jejich kontrolní součty](android-direct-update-raw-index.json) a [rozbalené soubory](android-direct-update-raw/) zachovávají také předchozí neúspěšné nebo neúplné pokusy. Položky `raw_evidence` ve záznamu QA odpovídají souborům v `android-direct-update-raw/final/`. [Původní záznam před doplněním rodičovské kontroly](android-direct-update-execution-original.json) je uchován beze změny; v závěrečném záznamu byla doplněna pouze část nezávislé kontroly.

Všechny čtyři původní PNG nezávisle prohlédl rodičovský kontrolní agent. Emulátor už u původní neupravené .33 vykresloval diagonální artefakty SwiftShaderu. Proto tyto snímky dokládají pozorované stavy aktualizace a otevření, nikoliv bezchybný vzhled na konkrétním telefonu.

### Původní .33: ověřená aktualizace připravená k instalaci

![Stará .33 s ověřenou aktualizací](android-direct-update/old33-verified-update-ready.png)

### Běžný systémový dialog aktualizace

![Android potvrzuje aktualizaci CATH Wallet](android-direct-update/system-update-confirmation.png)

### Dokončená instalace

![Android hlásí nainstalovanou aplikaci](android-direct-update/system-update-result.png)

### Nová .34: otevřená testovací peněženka

![Otevřená peněženka po aktualizaci](android-direct-update/new34-unlocked-overview.png)

## Meze ověření

Test proběhl na izolovaném emulátoru s novou prázdnou testovací peněženkou a řízenou HTTPS odpovědí na původním názvu serveru. Ověření TLS i vydavatelského podpisu zůstalo zapnuté, APK nebylo změněno ani znovu podepsáno testovacím klíčem. Síťová izolace byla aktivní před instalací. Produkční aktualizační stránku tento test neměnil.

Nejde o převod skutečných prostředků, test konkrétního telefonu ani důkaz ochrany celého uživatelského zůstatku. Pokračování dávek ověřují samostatné testy skutečného řídicího kódu se syntetickými RPC odpověďmi, starých záznamů migrace a rozhraní v CS/EN/DE. Každá nová dávka stále vyžaduje nový náhled a samostatné schválení.

Při samotném Android upgradu nebyl vložen a přehrán syntetický v1 záznam migrace. Tuto kompatibilitu pokrývají samostatné testy řídicího kódu a ukládání historie. Nulový zůstatek testovací peněženky doložil nativní engine; rozhraní v síťově izolovaném testu zůstalo ve stavu ověřování zůstatků.
