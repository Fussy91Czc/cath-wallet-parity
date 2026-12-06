# CATH Easy Pool 1.2.0

6. 12. 2026 | Linux x86_64 | Python 3.11+ | CATH Native 1.2.0

Úplná instalační sada s připraveným runtime, nikoli hotfix nebo aktivační kandidát. Hlavní síť: veřejné PQ pravidlo od bloku 4657, staking od 10000, původní genesis. Vlastní peněženka provozovatele zůstává lokální. Žádné rezervní těžení ani automatický přesun skutečných prostředků.

## Nová instalace
Rozbalte celý ZIP do nového adresáře. Doporučený server: Ubuntu 24.04 x86_64; Python 3.11+, CA certifikáty, unzip, systémové knihovny libsodium a libnettle. Instalátor ověří hash celé přiložené runtime sady, soubory a přesné verze nativních programů. Není nutná kompilace. Spusťte pod běžným účtem:
```sh
python3 scripts/install-operator.py
```
Příkazy níže spouštějte z kořene rozbalené sady. Každý dlouhodobý proces patří do samostatného terminálu nebo vlastní služby. Základní konfigurace používá loopback a původní porty. Všechny repliky musí zůstat nezávislé a mít vlastní databázi.
```sh
BUNDLE=operator-tools-node-1.2.0/CATH-Node-1.2.0
python3 node/node.py run --bundle "$BUNDLE"
# Druhý terminál:
python3 node/node.py run --bundle "$BUNDLE" --data ~/.local/share/cath-mainnet-b --p2p 39473 --rpc 39474 --zmq 39475
# Synchronizace A z veřejného peeru:
python3 node/node.py follow --bundle "$BUNDLE" --rpc 39471 --node a
# Synchronizace B z veřejného peeru:
python3 node/node.py follow --bundle "$BUNDLE" --rpc 39474 --node b
# Samostatné obousměrné followery uzavřených kol:
python3 "$BUNDLE/klienti/cath_peer.py" --network mainnet --source-port 39471 --target-port 39474 --follow
python3 "$BUNDLE/klienti/cath_peer.py" --network mainnet --source-port 39474 --target-port 39471 --follow
```
Vyčkejte na shodný ověřený tip hlavní sítě na obou uzlech. Pro nezávislý pool domluvte také odběr vlastních nových kol dalším veřejným protějškem: jednosměrný HTTPS odběr sám o sobě nerozšíří vaše bloky. Návod je v docs/node.cs.md. Nevystavujte soukromé RPC veřejnosti.

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py mempool --config pool/operator.local.json
# Samostatný terminál:
python3 pool/cath_pool.py serve --config pool/operator.local.json
# Samostatný terminál:
python3 pool/cath_pool.py payouts --config pool/operator.local.json
```
Mempool synchronizuje pouze veřejně přenositelné, nativně ověřené transakce mezi dvěma lokálními uzly. Vlastní běžící demony musejí odpovídat přesné verzi této sady, datovým adresářům a loopback konfiguraci. Při rozdílném tipu relay vyčká. Pro jednorázovou kontrolu použijte mempool --once. Veřejný Stratum bind nastavte až po ověření vlastního peeringu.

## Aktualizace existujícího poolu
Zastavte své staré služby. Vytvořte konzistentní zálohy původních dat, výplatní peněženky, účetnictví, podpisů i rozpracovaných journalů. Nové zdroje rozbalte vedle původní instalace. Přeneste pouze vlastní starý konfigurační soubor pool/operator.local.json; relativní cesty v něm nejprve převeďte na správné absolutní cesty. Nezakládejte novou peněženku ani nový ledger. Příklad (nahraďte skutečnými původními adresáři):
```sh
python3 scripts/install-operator.py --prepare-upgrade --data-a ~/.local/share/cath-mainnet --data-b ~/.local/share/cath-mainnet-b
```
Vznikne samostatný pool/operator.upgrade-1.2.0.json. Původní config se nepřepisuje. Zkontrolujte cesty ke stávajícím datům, výplatám, porty a provizní politiku. Spouštějte nové uzly se stejnými datovými adresáři a nový wrapper s touto novou konfigurací. Nepoužívejte starý daemon-only updater: změnila se i sada knihoven. Před nasazením vypněte případnou staženou rezervní službu z verze 1.1.4. Po potvrzení nové PQ transakce nepřecházejte zpět na starý nativní konsenzus.

## Pravidla přenosné sady
SHA-256d 43433, Scrypt 43434, RandomX 43435. POOL heslo x: 1 %, SOLO heslo solo: 2 %. Minimum 20 CATH pro nezávislý pool (oficiální LAJKTO služba má oddělené minimum 100 CATH a hodinové dávky). Zralost 60 potvrzení na obou uzlech. Zpracování zralých kol bez čekání na hodinový interval, dávky až 32 kol; při nedostatku vstupů se zmenší nepodepsaná dávka. Podepsaná dávka se vždy obnoví z původního journalu. Zahrnuty jsou opravy dvoublokových HTP kol a paralelní čtení obou uzlů; podepisování zůstává sériové.

## Ověření
- 15/15 praktických kontrol instalace, zachování identity výplatní peněženky a obou nativních uzlů na izolované kopii skutečného mainnetu; všechny tři Stratum porty naslouchaly a získaly nativní těžební plán.
- 18/18 skutečných kontrol obousměrného přenosu a potvrzení testovacích transakcí, neveřejné transakce zůstaly neveřejné.
- 12/12 těžebních fixture testů; 11/11 nových kontrol dvoublokových kol, skupinových výplat a zachování journalu; původní dvě sady výplatních regresí prošly.
- 2/2 nativních referenčních RandomX hashů; Linux knihovna má nespustitelný zásobník.
- Zkoušky proběhly na Linuxu x86_64 s runtime sestaveným v Debianu 11. Ubuntu 24.04 je doporučený cíl, nikoli samostatně otestovaný boot. Neposílali jsme skutečné výplaty ani netestovali potvrzení nových produkčních PQ převodů. Soukromá PQ varianta a hybridní autorita vydavatele zůstávají nedokončeny.

Zdroj jádra: 8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03. Nativní runtime obsahuje odpovídající uzel, CLI, RPC, RandomX, filtr veřejného mempoolu a potřebné knihovny. Podpis vydání používá původní důvěryhodnou identitu Ed25519. Provozní tajemství, skutečné peněženky ani ledger nejsou součástí sady.
