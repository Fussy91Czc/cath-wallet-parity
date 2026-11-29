# Catholic Coin · CATH

Projekt Jiřího Holého (FussyCraft / LAJKTO). Holy Trinity Protocol určuje střídání SHA-256d, Scrypt a RandomX ve společném řetězci CATH. Knižní rozhraní peněženky a Biblia Catholica vznikly pro tento projekt. [Autorství a licence](LICENSE) · [Licenční přehled](LICENSES.md)

## Kandidát peněženky 1.0.3

Zdrojový kandidát pro zobrazení verze peněženky, kontrolu aktualizací, průběh synchronizace a kapitolu Staking. [Přehled změn](wallet/android/PATCHLOG.md)

## Android peněženka 1.0.2

Pokud máš v telefonu CATH Wallet pro hlavní síť, otevři APK a zvol **Aktualizovat**. **Přehled → Moje peněženky** zpřístupní výběr i přidání knihy od první uložené adresy. V části **Těžba → Hlášky těžaře** najdeš zprávy poolu s časem. V **Odeslat** zadáš variabilní symbol. V **Přijmout** vytvoříš adresu s VS pro plátce. Historie zachová i úvodní nuly.

[Stáhnout Android ARM64](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.2.apk) · [Aktuální zdroje](wallet/android) · [Zdrojový balík 1.0.2](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-1.0.2-source.zip) · [Kontrolní součty a výsledky zkoušek](release/android-1.0.2.json)

**Hlavní síť CATH.** Těží se na SHA‑256d, Scrypt a RandomX. Oba uzly potvrdily první výplaty v bloku 132. Tato větev obsahuje údržbovou verzi výplatního programu 1.1.2. Zabalené vydání vychází z instalační sady RC2. [Samostatné zdroje a historie Gitu](https://lajkto.eu/cath/downloads/Catholic-Coin-CATH-1.0.0-rc2-payout-1.1.2.bundle) [Živý pool a vyhledání těžaře](https://lajkto.eu/pool/cath.php?lang=cs) · [Blok 468](https://lajkto.eu/pool/cath-explorer.php?lang=cs&view=mainnet&q=468)

**Výplatní program 1.1.2** kontroluje vstupy na obou uzlech a počká na potvrzení předchozí platby. [Kompletní aktualizovaná sada pro provozovatele](https://lajkto.eu/cath/downloads/CATH-Operator-1.0.0-rc2-payout-1.1.2.zip) · [Změny a testy](pool/PAYOUT-1.1.2.md)

| Dokument | Česky | English | Deutsch |
|---|---|---|---|
| Technický whitepaper | [Číst](docs/whitepaper.cs.md) | [Read](docs/whitepaper.en.md) | [Lesen](docs/whitepaper.de.md) |
| Biblia Catholica 0.4.0 | [PDF · 203 stran](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.0-cs.pdf) | [PDF · 217 pages](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.0-en.pdf) | [PDF · 226 Seiten](https://lajkto.eu/cath/downloads/Biblia-Catholica-0.4.0-de.pdf) |
| Vlastní uzel | [Návod](docs/node.cs.md) | [Node guide](docs/node.en.md) | [Knotenanleitung](docs/node.de.md) |
| Vlastní pool | [Návod](pool/README.md) | [Pool guide](pool/OPERATORS.en.md) | [Pool-Anleitung](pool/BETREIBER.de.md) |

Pro vlastní uzel a pool rozbal [úplný balík pro provozovatele](https://lajkto.eu/cath/downloads/CATH-Operator-1.0.0-rc2-payout-1.1.2.zip) a příkazy z návodu spusť v jeho kořenové složce. Obsahuje mj. zdroje, konfigurační vzor, web poolu, všechny tři whitepapery v PDF a tři úplné knihy. [Uzel Linux x86_64](https://lajkto.eu/cath/downloads/CATH-Node-1.0.0-rc1-linux-x86_64.tar.gz) · [Nativní zdroje](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip) · [Číst Bibli na webu](https://lajkto.eu/cath/biblia/)

| Peněženka | Stažení |
|---|---|
| Android ARM64 1.0.0 | [Podepsané APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.0.apk) |
| Linux x86_64 RC2 | [Ubuntu DEB](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.0-rc2-Ubuntu22.04-amd64.deb) · [AppImage](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.0-rc2-Linux-x86_64.AppImage) |
| Windows x64 RC1 | [Přenosný ZIP](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.0-rc1-Windows-x64.zip) |

Velikosti a SHA-256 peněženek jsou v [manifestu](release/assets.json). Windows RC1 nemá podpis Authenticode. SHA-256 kompletního balíku pro provozovatele je `f43e7937b6a935c2c0b01586b71d5b4cc88fc7d1505ae1950d6955f3c80725dd`.

Na mobilu otevři Android peněženku pro hlavní síť a klepni na **Těžba → Spustit těžbu**. Mainnet používá `46.36.37.246:43433` pro SHA-256d, `43434` pro Scrypt a `43435` pro RandomX. Testnet používá porty `43333–43335`. Fyzický Android na testnetu ukázal 12,3 H/s, 402 přijatých a 0 odmítnutých podílů. Sdílená těžba má provizi 1 %, SOLO 2 %. Minimum pro výplatu těžaři je 20 CATH.
