# Catholic Coin · CATH

Projekt Jiřího Holého (FussyCraft / LAJKTO). Holy Trinity Protocol určuje střídání SHA-256d, Scrypt a RandomX ve společném řetězci CATH. Knižní rozhraní peněženky a Biblia Catholica vznikly pro tento projekt. [Autorství a licence](LICENSE) · [Licenční přehled](LICENSES.md)

[Oficiální logo Catholic Coin · PNG, SVG a ICO](https://lajkto.eu/cath/logo/)

**Komunitní milník (8. 12. 2026):** [Vlastní nativní CATH uzel na telefonu Android – plná synchronizace 5 243 bloků (CZ/EN/DE)](docs/news/2026-12-08-android-community-node.md).

## Stažení pro hlavní síť

| Součást | Stažení | Návod nebo zdroj |
|---|---|---|
| **Biblia Catholica 0.4.2** | [Česky · 205 stran](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-cs.pdf) · [English · 219 pages](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-en.pdf) · [Deutsch · 228 Seiten](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-de.pdf) | [Číst Druhý břeh online](https://lajkto.eu/cath/biblia/#chapter-067-8) · [Kompletní vydání CZ/EN/DE](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-CZ-EN-DE.zip) |
| **Mining Hotfix 1.1.3** | [Oprava poolu pro stávající sadu (ZIP)](https://lajkto.eu/cath/downloads/CATH-Pool-Mining-Hotfix-1.1.3.zip) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Pool-Mining-Hotfix-1.1.3-SHA256SUMS.txt) | [Postup, kompatibilita a výsledky testů](pool/MINING-HOTFIX-1.1.3.md) |
| **Pool Easy Setup 1.2.0** | [Úplný ZIP s nativním runtime](https://lajkto.eu/cath/downloads/CATH-Operator-1.2.0-Easy-Pool-linux-x86_64.zip) | [Instalace a konfigurace](#pool-easy-setup) · [Zdroje poolu](pool/) |
| **Uzel 1.2.0** | [Ověřené vydání pro Linux a Windows na GitHubu](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-node-v1.2.0) | [Spuštění a synchronizace](docs/node.cs.md) · [Podepsaný manifest celého balíku](node-updates/cath-node-updates-v1.json) |
| **Peněženka Android ARM64** | [Podepsané APK 1.0.34 · preview v aktualizátoru](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk) · [GitHub preview](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-android-v1.0.34-preview) · [Předchozí 1.0.33](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.33.apk) · [Stabilní 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.27.apk) | [Oprava pokračování migrace a stav vydání](wallet-releases/1.0.34/STATUS.md) · [Přímá aktualizace .33 → .34](wallet-releases/1.0.34/Android-direct-update-verification.md) · [SHA-256 .34](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.34-SHA256SUMS.txt) |
| **Peněženka Windows x64** | [ZIP 1.0.31 · preview](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.31-Windows-x64.zip) · [Stabilní 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Windows-x64.zip) | [Desktop 1.0.31 · GitHub](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-desktop-v1.0.31-preview) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.31-Desktop-SHA256SUMS.txt) |
| **Peněženka Debian 13** | **Aktualizace dočasně pozastavené** | [Stav bezpečnostního prověření a podklady](wallet-releases/1.0.33/Debian13-security-hold.md) |
| **Peněženka Ubuntu 22.04** | [DEB 1.0.34 · Linux](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb) · [Stabilní 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Ubuntu22.04-amd64.deb) | [Linux 1.0.34 · GitHub](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt) |
| **Peněženka Linux AppImage** | [AppImage 1.0.34 · Linux](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage) · [Stabilní 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Linux-x86_64.AppImage) | [Linux 1.0.34 · GitHub](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt) |
| **Peněženka Debian 11 Legacy** | [TAR.GZ 1.0.34 · Linux](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz) · [Stabilní 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Linux-Legacy-Debian11-x86_64.tar.gz) | [Návod pro Debian 11](wallet/linux/) · [Linux 1.0.34 · GitHub](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt) |

**Android 1.0.34 (9. 12. 2026):** Opravuje pokračování veřejné postkvantové migrace po potvrzení všech dříve odeslaných transakcí, také po ukončeném nebo pozastaveném běhu. V panelu migrace zvol **Pokračovat další dávkou**, připrav nový náhled a další dávku schval samostatně. Dosavadní historie zůstává zachovaná; příprava ani kontrola potvrzení nic neodesílá. Skutečná původní **1.0.33** prošla řízeným testem stažení, ověření podpisu a aktualizace přes systémový instalátor na **1.0.34**. Prázdná testovací peněženka, klíče, adresa, kontakt a odemčení původním heslem zůstaly zachované. Nejde o test převodu skutečných prostředků ani konkrétního telefonu. [Poznámky k vydání](Android-1.0.34-Release-Notes.md) · [Původní doklady a snímky](wallet-releases/1.0.34/Android-direct-update-verification.md).

**Linux 1.0.34 (9. 12. 2026):** [Vydáno pro Ubuntu 22.04, Debian 11 Legacy a AppImage](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.34) a nabídnuto v oficiálním aktualizátoru. Přináší stejné pokračování migračních dávek jako Android .34. Skutečné veřejné .33 balíčky prošly aktualizací s prázdnými testovacími peněženkami: stažení přesného souboru, instalace nebo výměna programu, zachování klíčů, adresy a kontaktu i odemčení původním heslem. Původní GUI snímky prošly nezávislou vizuální kontrolou. AppImage bylo ověřeno rozbalením a spuštěním; FUSE a převod skutečných prostředků tím nejsou ověřené. Nezměněný shipping parser správně vybral všech sedm kanálů v CS/EN/DE. [Poznámky k vydání](Linux-1.0.34-Release-Notes.md) · [Přesné sestavení a kvalifikace](wallet-releases/1.0.34/linux-preview-manifest.json) · [Aktuální stav a doklady zveřejnění](wallet-releases/1.0.34/STATUS.md).

**Windows:** Veřejný kanál zůstává na **1.0.31** (preview). Nový **kandidát 1.0.34** je sestavený ze stejného veřejného GUI zdroje, zachovává původní runtime a prošel osmi cílenými sadami. Úplná běžná aktualizace však zůstává neověřená: dřívější pokus zastavilo reputační upozornění SmartScreen při spuštění nepodepsané veřejné .31. Žádné potlačení ochrany nebylo použité. [Stav nového kandidáta a přesné doklady](wallet-releases/1.0.34/Windows-candidate-status.md) · [Původní snímek a runtime hold](qa/windows/results/48284744084-1/README.md).

**Debian 13:** Vydání zůstává pozastavené kvůli neuzavřenému nálezu Defenderu. Archivované .27/.31/.33 obsahují stejné bajty prověřované RPC součásti. Nově je doložen vztah k uchovanému výstupu sestavení a zdrojovému archivu, ale nemáme nezávislý reprodukovatelný rebuild ani verdikt Microsoftu. [Bezpečnostní pozastavení](wallet-releases/1.0.33/Debian13-security-hold.md) · [Doplněné podklady původu](wallet-releases/1.0.34/Debian13-provenance-followup.md).

Soukromá PQ migrace a společná platba z běžného a PQ zůstatku zůstávají nedokončené. Neověřený zůstatek není nula. Po schválení nové migrační dávky nepřecházej na starší aplikaci, která neumí nový formát historie v2. Společné stabilní GitHub vydání zůstává **1.0.27**; aktuální Android a Linux jsou samostatná preview. macOS a iOS zatím nemají vydané balíčky. [Předchozí doklady Android 1.0.33](wallet-releases/1.0.33/Android-direct-update-verification.md) · [Oficiální aktualizační kanál](https://lajkto.eu/cath/mainnet/).

[Podrobný stav vydání 1.0.33 a aktualizací ze starších peněženek](wallet-releases/1.0.33/STATUS.md) · [Testy platebního prototypu a zbývající integrace](qa/payment-routing/).

Veřejná PQ pravidla na produkčních uzlech jsou aktivní od výšky 4657. Potvrzená migrace je nutná pro ochranu konkrétních prostředků. [Stabilní vydání 1.0.27 na GitHubu](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-v1.0.27) · [Stav PQ ochrany](https://lajkto.eu/postquantum/)

**Důležitý PQ patch (7. 12. 2026):** [PQ-2026-12-07-01 / Wallet 1.0.27](wallet-releases/PQ-PATCH-1.0.27.md). Oprava je vydaná pro všech šest platforem. Android 1.0.27 prošel opakovaným testem aktualizace a startu na emulátoru Android 15.

## Pool Easy Setup

**Aktuální úplná sada 1.2.0** obsahuje nativní uzel i podpisovou peněženku 1.2.0, RandomX, všechny tři Stratum algoritmy, obousměrný veřejný mempool a opravené zpracování zralých kol. Instalátor nekompiluje a nepřepisuje existující konfiguraci. Přenosné minimum zůstává 20 CATH a provize 1 % POOL / 2 % SOLO. Starší 1.1.3 je historický hotfix; stažená 1.1.4 se nesmí nasazovat.

[Návod CZ](pool/README.md) · [English](pool/OPERATORS.en.md) · [Deutsch](pool/BETREIBER.de.md) · [Instalátor](scripts/install-operator.py) · [Vydání Easy Pool](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-pool-v1.2.0)

## Uzly hlavní sítě

[Stav uzlu A](https://lajkto.eu/cath/mainnet/native-peer.php?node=a&action=tip) · [Stav uzlu B](https://lajkto.eu/cath/mainnet/native-peer.php?node=b&action=tip) · [Spouštěč a synchronizace](node/node.py) · [HTTPS protějšek](node/https-peer/) · [Prohlížeč bloků](https://lajkto.eu/pool/cath-explorer.php?lang=cs&view=mainnet)

| Dokument | Česky | English | Deutsch |
|---|---|---|---|
| Technický whitepaper | [Číst](docs/whitepaper.cs.md) | [Read](docs/whitepaper.en.md) | [Lesen](docs/whitepaper.de.md) |
| Vlastní uzel | [Návod](docs/node.cs.md) | [Node guide](docs/node.en.md) | [Knotenanleitung](docs/node.de.md) |

## Peněženky

V Androidu otevři **Nastavení → Aktualizace peněženky → Zkontrolovat aktualizace**, stáhni ověřenou aktualizaci a potvrď instalaci v Androidu. Peněženku neodinstalovávej ani nemaž její data. Na počítači kontrola aktualizací otevře odkaz na balíček pro tvůj systém; instalaci spouštíš ručně. Pokud starší instalace na Ubuntu nabídne AppImage, můžeš stáhnout Ubuntu DEB z tabulky výše. **Přehled → Moje peněženky** zpřístupní výběr i přidání knihy od první uložené adresy. V části **Těžba → Hlášky těžaře** najdeš zprávy poolu s časem. V **Odeslat** zadáš variabilní symbol. V **Přijmout** vytvoříš adresu s VS pro plátce. Historie zachová i úvodní nuly.

Desktop 1.0.27 zachovává adresář, šifrované zprávy příjemci, skutečné počty potvrzení a vlastní uzel se stažením z GitHubu, automatickým startem a obnovou po pádu. Příjemce zprávy musí nejprve aktualizovat a otevřít svou peněženku. Zachovává Oltář, Bibli, Zpovědnici, společnou těžbu i SOLO. [Úplné zdroje GUI 1.0.34](wallet/android/) · [Manifest a ověření zdrojů GUI 1.0.34](wallet-releases/1.0.34/linux-build/source-manifest.json) · [Zdrojový balík stabilního GUI 1.0.27](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-source.zip) · [Nativní zdroje 1.2.0](https://lajkto.eu/cath/downloads/CATH-Native-1.2.0-source.zip) · [Poznámky k vydání desktop](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Release-Notes.md)

## Těžba na oficiálním poolu

Na mobilu otevři Android peněženku pro hlavní síť a klepni na **Těžba → Algoritmus těžby**, vyber SHA-256d, Scrypt nebo RandomX a klepni na **Spustit těžbu**. Mainnet používá `46.36.37.246:43433` pro SHA-256d, `43434` pro Scrypt a `43435` pro RandomX. Testnet používá porty `43333–43335`. Sdílená těžba má provizi 1 %, SOLO 2 %. Na oficiálním poolu je minimum pro výplatu 100 CATH. Nové splatné výplaty se zařazují jednou za hodinu; odměny musejí mít alespoň 60 potvrzení na obou uzlech. Již rozpracované dávky se automaticky dokončují. Platbu musí dále potvrdit blockchain, jehož postup vyžaduje všechny tři algoritmy. [Veřejný pool](https://lajkto.eu/pool/cath.php?lang=cs) · [Statistiky pro VeinPool](web/mainnet/veinpool-api.md) · [Hlavní síť CATH](https://lajkto.eu/cath/mainnet/?lang=cs)
