# Catholic Coin · CATH

Projekt Jiřího Holého (FussyCraft / LAJKTO). Holy Trinity Protocol určuje střídání SHA-256d, Scrypt a RandomX ve společném řetězci CATH. Knižní rozhraní peněženky a Biblia Catholica vznikly pro tento projekt. [Autorství a licence](LICENSE) · [Licenční přehled](LICENSES.md)

[Oficiální logo Catholic Coin · PNG, SVG a ICO](https://lajkto.eu/cath/logo/)

## Stažení pro hlavní síť

| Součást | Stažení | Návod nebo zdroj |
|---|---|---|
| **Biblia Catholica 0.4.2** | [Česky · 205 stran](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-cs.pdf) · [English · 219 pages](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-en.pdf) · [Deutsch · 228 Seiten](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-de.pdf) | [Číst Druhý břeh online](https://lajkto.eu/cath/biblia/#chapter-067-8) · [Kompletní vydání CZ/EN/DE](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.2-CZ-EN-DE.zip) |
| **Pool Easy Setup RC2** | [ZIP s instalátorem a výplatami 1.1.2](https://lajkto.eu/cath/downloads/CATH-Operator-1.0.0-rc2-payout-1.1.2.zip) | [Instalace a konfigurace](#pool-easy-setup) · [Zdroje poolu](pool/) |
| **Uzel 1.0.0-rc1** | [Linux x86_64](https://lajkto.eu/cath/downloads/CATH-Node-1.0.0-rc1-linux-x86_64.tar.gz) · [Windows x64](https://lajkto.eu/cath/downloads/CATH-Node-1.0.0-rc1-Windows-x64.zip) | [Spuštění a synchronizace](docs/node.cs.md) · [Nativní zdroje](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip) |
| **Peněženka Android 1.0.6** | [Podepsané APK pro ARM64](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.6.apk) | [Podpis balíku](release/android-1.0.6.json) · [Zdrojový balík 1.0.6](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.6-source.zip) |
| **Peněženka Windows 1.0.7** | [Přenosný ZIP pro x64](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.7-Windows-x64.zip) | [Změny zdrojů pro Windows](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.7-Windows-source-changes.zip) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.7-Windows-SHA256SUMS.txt) |
| **Peněženka Debian 13 1.0.6** | [DEB pro amd64](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.6-Debian13-amd64.deb) | [Zdrojový balík 1.0.6](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.6-source.zip) |
| **Peněženka Linux 1.0.5** | [Ubuntu 22.04 AMD64 DEB](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.5-Ubuntu22.04-amd64.deb) · [AppImage pro x86_64](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.5-Linux-x86_64.AppImage) | [Zdrojový balík](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-1.0.5-source.zip) |
| **Peněženka Linux Legacy 1.0.5** | [Debian 11 x86_64 TAR.GZ](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.5-Linux-Legacy-Debian11-x86_64.tar.gz) | [Spuštění na Debianu 11](wallet/linux/) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.5-Linux-Legacy-Debian11-x86_64-SHA256SUMS.txt) |

Velikosti a SHA-256 obsahuje [manifest vydání](release/assets.json). [Nástroj pro stažení](release/fetch.py) zkontroluje obě hodnoty. [SHA-256 vydání peněženky 1.0.6](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.6-SHA256SUMS.txt)

## Pool Easy Setup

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

Peněženka 1.0.5 pro Debian 11 obsahuje Oltář s dobrovolnými satirickými příspěvky a Bibli s ilustrovaným Druhým břehem. Předchozí vydání přidalo Zpovědnici, spuštění po přihlášení a samostatnou volbu automatického startu těžby se zamčenou peněženkou. Nabízí společnou těžbu i SOLO. Pro další platformy jsou změny zatím ve zdrojích. [Aktuální zdroje](wallet/android/) · [Přehled změn](wallet/android/PATCHLOG.md)

## Těžba na oficiálním poolu

Na mobilu otevři Android peněženku pro hlavní síť a klepni na **Těžba → Spustit těžbu**. Mainnet používá `46.36.37.246:43433` pro SHA-256d, `43434` pro Scrypt a `43435` pro RandomX. Testnet používá porty `43333–43335`. Sdílená těžba má provizi 1 %, SOLO 2 %. Minimum pro výplatu těžaři je 20 CATH. [Veřejný pool](https://lajkto.eu/pool/cath.php?lang=cs) · [Statistiky pro VeinPool](web/mainnet/veinpool-api.md) · [Hlavní síť CATH](https://lajkto.eu/cath/mainnet/?lang=cs)
