# Catholic Coin · CATH

Projekt Jiřího Holého (FussyCraft / LAJKTO). Holy Trinity Protocol určuje střídání SHA-256d, Scrypt a RandomX ve společném řetězci CATH. Knižní rozhraní peněženky a Biblia Catholica vznikly pro tento projekt. [Autorství a licence](LICENSE) · [Licenční přehled](LICENSES.md)

[Oficiální logo Catholic Coin · PNG, SVG a ICO](https://lajkto.eu/cath/logo/)

## Stažení pro hlavní síť

| Součást | Stažení | Návod nebo zdroj |
|---|---|---|
| **Biblia Catholica 0.4.2** | [Česky · 205 stran](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-cs.pdf) · [English · 219 pages](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-en.pdf) · [Deutsch · 228 Seiten](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-de.pdf) | [Číst Druhý břeh online](https://lajkto.eu/cath/biblia/#chapter-067-8) · [Kompletní vydání CZ/EN/DE](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-CZ-EN-DE.zip) |
| **Mining Hotfix 1.1.3** | [Oprava poolu pro stávající sadu (ZIP)](https://lajkto.eu/cath/downloads/CATH-Pool-Mining-Hotfix-1.1.3.zip) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Pool-Mining-Hotfix-1.1.3-SHA256SUMS.txt) | [Postup, kompatibilita a výsledky testů](pool/MINING-HOTFIX-1.1.3.md) |
| **Pool Easy Setup RC2** | [ZIP s instalátorem a výplatami 1.1.2](https://lajkto.eu/cath/downloads/CATH-Operator-1.0.0-rc2-payout-1.1.2.zip) | [Instalace a konfigurace](#pool-easy-setup) · [Zdroje poolu](pool/) |
| **Uzel 1.1.0** | [Ověřené vydání pro Linux a Windows na GitHubu](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-node-v1.1.0) | [Spuštění a synchronizace](docs/node.cs.md) · [Podepsaný aktualizační kanál](node-updates/cath-node-updates-v1.json) |
| **Peněženka Android ARM64 1.0.23** | [Podepsané APK 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.23.apk) | [Manifest a podpis](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-release-manifest.json) |
| **Peněženka Windows x64 1.0.23** | [ZIP 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Windows-x64.zip) | [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-SHA256SUMS.txt) |
| **Peněženka Debian 13 1.0.23** | [DEB 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Debian13-amd64.deb) | [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-SHA256SUMS.txt) |
| **Peněženka Ubuntu 22.04 1.0.23** | [DEB 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Ubuntu22.04-amd64.deb) | [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-SHA256SUMS.txt) |
| **Peněženka Linux AppImage 1.0.23** | [AppImage 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Linux-x86_64.AppImage) | [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-SHA256SUMS.txt) |
| **Peněženka Debian 11 Legacy 1.0.23** | [TAR.GZ 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Linux-Legacy-Debian11-x86_64.tar.gz) | [Návod](wallet/linux/) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-SHA256SUMS.txt) |

**Aktuální vydání 1.0.23 (5. 12. 2026):** všech šest balíčků je dostupných na oficiálním webu. Oprava opakovaných výzev k záloze, trvalé rozlišení uložené a ověřené zálohy, černobílý štít v Přehledu a Nastavení. Android používá původní podpis; aktualizuj bez odinstalování. Dosavadní nativní jádro zůstává stejné. Postkvantové převody na mainnetu dosud nejsou aktivní.

[Manifest Android](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-release-manifest.json) · [Manifest desktop](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-release-manifest.json) · [Zdrojový kód GUI 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-source.zip) · [Poznámky k vydání Android CZ/EN/DE](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Release-Notes.md) · [Poznámky k vydání desktop](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-Release-Notes.md) · [Archiv předchozích vydání](https://github.com/Fussy91Czc/cath-wallet-parity/releases) · [Stav PQ ochrany](https://lajkto.eu/postquantum/)

## Pool Easy Setup

**Těžební oprava 1.1.3:** Aktuální zdroje v tomto repozitáři ji již obsahují. Při instalaci ze staršího ZIPu s výplatami 1.1.2 nejprve použij [ověřovaný opravný balíček](pool/MINING-HOTFIX-1.1.3.md). Opravuje obtížnost podílů POOL i SOLO pro SHA-256d, Scrypt a RandomX a používá již vydaný uzel 1.1.0. Existující konfiguraci a data zachovává; přenosná výplatní implementace má dál minimum 20 CATH a původní zpracování kol.

Sada pro Ubuntu 24.04 x86_64 obsahuje Stratum pro všechny tři algoritmy, konfigurační vzor, web poolu a návody pro dvě repliky hlavní sítě. Po instalaci závislostí spusť z kořene sady nebo tohoto repozitáře `python3 scripts/install-operator.py`. Instalátor ověří archiv uzlu i zdrojů, sestaví podpisovou peněženku a RandomX a vytvoří konfiguraci. Výplatní program 1.1.2 ověřuje před podpisem i odesláním vstupy na obou uzlech.

[Návod v češtině](pool/README.md) · [English](pool/OPERATORS.en.md) · [Deutsch](pool/BETREIBER.de.md) · [Instalátor](scripts/install-operator.py) · [Změny ve výplatách](pool/PAYOUT-1.1.2.md)

## Uzly hlavní sítě

[Stav uzlu A](https://lajkto.eu/cath/mainnet/native-peer.php?node=a&action=tip) · [Stav uzlu B](https://lajkto.eu/cath/mainnet/native-peer.php?node=b&action=tip) · [Spouštěč a synchronizace](node/node.py) · [HTTPS protějšek](node/https-peer/) · [Prohlížeč bloků](https://lajkto.eu/pool/cath-explorer.php?lang=cs&view=mainnet)

| Dokument | Česky | English | Deutsch |
|---|---|---|---|
| Technický whitepaper | [Číst](docs/whitepaper.cs.md) | [Read](docs/whitepaper.en.md) | [Lesen](docs/whitepaper.de.md) |
| Vlastní uzel | [Návod](docs/node.cs.md) | [Node guide](docs/node.en.md) | [Knotenanleitung](docs/node.de.md) |

## Peněženky

Pokud máš v telefonu CATH Wallet pro hlavní síť, otevři APK a zvol **Aktualizovat**. **Přehled → Moje peněženky** zpřístupní výběr i přidání knihy od první uložené adresy. V části **Těžba → Hlášky těžaře** najdeš zprávy poolu s časem. V **Odeslat** zadáš variabilní symbol. V **Přijmout** vytvoříš adresu s VS pro plátce. Historie zachová i úvodní nuly.

Desktop 1.0.23 zachovává adresář, šifrované zprávy příjemci, skutečné počty potvrzení a vlastní uzel se stažením z GitHubu, automatickým startem a obnovou po pádu. Příjemce zprávy musí nejprve aktualizovat a otevřít svou peněženku. Zachovává Oltář, Bibli, Zpovědnici, společnou těžbu i SOLO. [Aktuální zdroje rozhraní](wallet/android/) · [Aktuální zdrojový balík GUI 1.0.23](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-source.zip) · [Zdroje nezměněného nativního jádra 1.0.22](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.22-source.zip) · [Poznámky k vydání desktop](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.23-Desktop-Release-Notes.md)

## Těžba na oficiálním poolu

Na mobilu otevři Android peněženku pro hlavní síť a klepni na **Těžba → Algoritmus těžby**, vyber SHA-256d, Scrypt nebo RandomX a klepni na **Spustit těžbu**. Mainnet používá `46.36.37.246:43433` pro SHA-256d, `43434` pro Scrypt a `43435` pro RandomX. Testnet používá porty `43333–43335`. Sdílená těžba má provizi 1 %, SOLO 2 %. Na oficiálním poolu je minimum pro výplatu 100 CATH. Nové splatné výplaty se zařazují jednou za hodinu; odměny musejí mít alespoň 60 potvrzení na obou uzlech. Již rozpracované dávky se automaticky dokončují. Platbu musí dále potvrdit blockchain, jehož postup vyžaduje všechny tři algoritmy. [Veřejný pool](https://lajkto.eu/pool/cath.php?lang=cs) · [Statistiky pro VeinPool](web/mainnet/veinpool-api.md) · [Hlavní síť CATH](https://lajkto.eu/cath/mainnet/?lang=cs)
