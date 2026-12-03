# Provoz vlastního CATH poolu

## Těžební oprava 1.1.3 a verze nástrojů

[Mining Hotfix 1.1.3](MINING-HOTFIX-1.1.3.md) je oprava Stratum pro stávající sadu, nikoli nová výplatní implementace. Před použitím opravy ověř kompatibilní původní soubory podle jejího návodu.

Pro novou instalaci tento instalátor používá již vydaný uzel **1.1.0**. Podpisová peněženka a RandomX se nadále sestavují z odděleně připnutého archivu `CATH-1.0.0-rc1-source.zip`; klient peněženky se kontroluje jako `CATH Native 1.0.0 (mainnet)`, uzel jako `CATH Native 1.1.0 (mainnet)`. Starší zdroj peněženky se nepoužívá k nahrazení uzlu. Archiv uzlu obsahuje běhové knihovny a na Linuxu vyžaduje glibc 2.38 nebo novější; doporučeným cílem zůstává Ubuntu 24.04 x86_64.

Existující `pool/operator.local.json` instalátor zachová a ihned skončí. Tím neaktualizuje dříve nastavenou cestu k uzlu ani existující služby. Oprava zachovává provozní data, výplatní konfiguraci a ledger. Pro existující provoz před použitím nové cesty ověř, že obě repliky již používají uzel 1.1.0.

### Výplatní pravidla

Přenosná sada zachovává původní minimum **20 CATH** a zpracování zralých kol bez hodinového plánovače. Oficiální LAJKTO pool má samostatně nasazenou politiku **100 CATH = 10000000000 atomů**, nové dávky po **3600 sekundách**, opakování původních rozpracovaných transakcí po **20 sekundách** a dohánění nejvýše **32 kol** v dávce. V obou případech se zralost ověřuje po **60 potvrzeních na obou uzlech**. Těžební hotfix nepřenáší tuto samostatnou hodinovou výplatní politiku do přenosné sady.

## Rychlá instalace farnosti na Ubuntu 24.04 x86_64

Z kořene rozbalené sady doinstaluj sestavovací závislosti. Druhý příkaz spusť pod účtem provozovatele. Stáhne zdroje a uzel s ověřeným SHA-256, sestaví podpisovou peněženku a RandomX a připraví místní konfiguraci. Opakované spuštění zachová nastavení.

```sh
sudo apt-get install python3 ca-certificates unzip build-essential cmake ninja-build git pkg-config libboost-system-dev libboost-filesystem-dev libboost-thread-dev libboost-chrono-dev libboost-regex-dev libboost-serialization-dev libboost-program-options-dev libboost-date-time-dev libboost-locale-dev libssl-dev libsodium-dev libzmq3-dev libunbound-dev libusb-1.0-0-dev libhidapi-dev libreadline-dev libunwind-dev libexpat1-dev nettle-dev
python3 scripts/install-operator.py
```

Uzly spusť v samostatných terminálech. V povelu pro každý uzel a oba vzájemné followery z návodu použij níže uvedenou cestu k balíku. Pak pokračuj zřízením výplatní peněženky a spuštěním poolu a výplat.

```sh
BUNDLE=operator-tools-node-1.1.0/CATH-Node-1.1.0
python3 node/node.py run --bundle "$BUNDLE"
```

[API, RPC & Stratum (EN)](../docs/pool-integration.en.md)

Tato startovací sada obsahuje referenční Stratum server pro všechny tři algoritmy, účetnictví 1.1.1, nativní výplaty, veřejný stav a návod pro vlastní uzly. Každý provozovatel vytváří vlastní výplatní peněženku na svém serveru. Vzorová politika účtuje 1 % při společné těžbě a 2 % při SOLO a posílá provizi zakladateli CATH na adresu uvedenou v konfiguraci. Tyto sazby a příjemce jsou v podepsaném dokladu. Při použití této sady dostává provizi zakladatel i z nezávisle hostovaného poolu.

## Příprava

1. Na svém Linuxu spusť dvě repliky včetně vzájemné synchronizace a dohodni odběr svých kol jiným uzlem podle [návodu](../docs/node.cs.md).
2. Použij Python 3.11+, běhové knihovny libsodium a libnettle a nativní peněženku sestavenou z uvedených zdrojů. Kompilátor, CMake, Ninja, Boost, OpenSSL, libunbound, libzmq a ostatní závislosti uvádí CMake v nativním balíku.
3. Z kořene sady stáhni ověřené zdroje a sestav lokální podpisovou peněženku a knihovnu RandomX. Příklad názvu výstupu přebíráme z CMake cíle `simplewallet`.

```sh
python3 release/fetch.py core-source --dest downloads
unzip -q downloads/CATH-1.0.0-rc1-source.zip 'native/*' -d sources
cmake -S sources/native -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATH_NETWORK=mainnet -DMANUAL_SUBMODULES=ON -DUSE_DEVICE_TREZOR=OFF -DBUILD_TESTS=OFF -DUSE_LTO=OFF -DARCH=x86-64
cmake --build build --target simplewallet --parallel 2
cp build/bin/lajkto-wallet-cli build/bin/cath-wallet-cli
cmake -S sources/native/external/randomx -B build-randomx -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON
cmake --build build-randomx --target randomx --parallel 2
sha256sum build/bin/cath-wallet-cli
cp pool/operator.example.json pool/operator.local.json
```

Zkontroluj původ a síť sestaveného klienta příkazem `build/bin/cath-wallet-cli --version`. Do `wallet_cli_sha256` ve své kopii konfigurace zapiš kontrolní součet ověřené sestavy. Různé překladače a knihovny mohou vytvořit jiný součet. Příklad obsahuje SHA-256 sestavy nasazené na oficiálním poolu. Cesty ke knihovnám i programům se vyhodnocují relativně k souboru konfigurace. Povolené porty a příjemce provize jsou v něm vidět před vytvořením peněženky.

## První spuštění na serveru poolu

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py serve --config pool/operator.local.json
```

První příkaz vytvoří novou peněženku a nativně podepíše účel, adresu pro provizi a sazby. Opakování ověří existující peněženku. `serve` obsluhuje Stratum v popředí. V dalším terminálu na témže serveru spusť výplatní proces.

```sh
python3 pool/cath_pool.py payouts --config pool/operator.local.json
```

V adresáři `runtime/mainnet` uchovávej peněženku, heslo a účetní databázi na trvalém svazku. Před přechodem na jiný stroj zálohuj celé soukromé umístění při zastavených vlastních procesech. Veřejně vystav jen adresář webu, statistický soubor a kopii veřejného dokladu `payoutd/owner-proof.json`. Jeho podpis lze ověřit příkazem `python3 pool/engine/owner/verify_pool_owner.py CESTA_K_VEREJNEMU_DOKLADU`. Nepřidávej provozní data do Gitu.

## Těžba a veřejná stránka

Výchozí poslech je místní. Teprve po ověření spojení mezi protějšky nastav ve vlastní konfiguraci `bind` na rozhraní určené těžařům, zpřístupni tři Stratum porty dle tabulky a spusť Stratum s touto konfigurací. Do `web/pool-config.json` zapiš vlastní hostname, veřejnou URL podpisu, vlastní blokový endpoint a cestu k živým statistikám. Všechny tři těžební porty mají stejné rozdělení jako na oficiálním poolu.

| Port | Algoritmus | Protokol |
|---|---|---|
| 43433 | SHA-256d | Stratum V1 |
| 43434 | Scrypt | Stratum V1 |
| 43435 | RandomX | XMRig rx/0 |

Login je vlastní hlavní adresa CATH, případně s příponou `.worker`. Heslo `x` zvolí společnou těžbu, `solo` připíše čistou odměnu za nalezený blok nálezci. U společného režimu se přijatá práce počítá pro příslušný algoritmus a kolo. Po 60 potvrzeních posledního bloku kontrolují výplatu dva uzly. Adresa těžaře dostane celý čistý nárok od 20 CATH včetně. Nevyplacené podíly se převádějí přes algoritmy i režimy. Provize se vypořádá v každém zralém kole a hradí se z ní poplatek sítě.

Při provozu jako služba nastav pro oba místní procesy odpovídající účet a správce procesů svého serveru. Sdílený pool nepotřebuje veřejné wallet RPC. Stratum lze izolovat tak, aby mělo přístup jen k veřejnému dokladu, konfiguraci, účetnictví a statistikám. Soukromé soubory peněženky potřebuje jen proces výplat.
