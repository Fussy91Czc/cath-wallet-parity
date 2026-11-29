# Vlastní uzel CATH na Linuxu

Počítej s Ubuntu 24.04 x86_64 nebo kompatibilním systémem, Pythonem 3.11+ a připojením přes HTTPS. Příkazy spouštěj z kořene tohoto balíku na svém stroji pod běžným účtem. Uzel spouštíš v popředí. Otevření příchozího portu pro samotnou repliku není potřeba.

## 1. Balík a jeho původ

Stáhni uzel a ověř přesné bajty archivu příkazem níže. Příkaz používá SHA-256 uložený v tomto vydání. Samostatný kontrolní součet vydavatele je na stránce stažení.

```sh
python3 release/fetch.py node --dest downloads
tar -xzf downloads/CATH-Node-1.0.0-rc1-linux-x86_64.tar.gz
./CATH-Node-1.0.0-rc1/cath-node --version
```

Očekávaný výpis obsahuje `CATH Native 1.0.0 (mainnet)`. Pokud už máš úplný balík pro provozovatele, archiv uzlu najdeš v přiložené složce `release-assets/`.

## 2. Spuštění a synchronizace

V prvním terminálu spusť místní uzel. Při prvním spuštění použije nový adresář `~/.local/share/cath-mainnet`. Přepínačem `--data` lze zvolit jiný prázdný adresář.

```sh
python3 node/node.py run
```

Ve druhém terminálu otevřeném v témže adresáři ověř identitu uzlu a spusť synchronizaci uzavřených kol.

```sh
python3 node/node.py check
python3 node/node.py follow --node a
```

Hodnota `genesis` musí být `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`, `rules` musí být 1 a `staking_height` 10000. `check` počítá výšku od nuly stejně jako veřejný explorer. V nástroji pro synchronizaci je `height` počet bloků včetně genesis. Porovnej lokální `tip` s hashem posledního bloku veřejného uzlu. Jednorázovou kontrolu bez dalšího sledování provede `python3 node/node.py sync --node b`.

Přepínač démona `--offline` přenechává síťový přenos klientovi `follow`. Uzel dál ověřuje každý přijatý blok. Lokální RPC naslouchá na `127.0.0.1:39471`. Ukonči jednotlivé procesy pomocí Ctrl+C v jejich terminálech. Při příštím spuštění použij stejný datový adresář.

## 3. Druhá replika a vlastní protějšek

Pro pool použij dvě samostatné databáze. Spusť další uzel v samostatném terminálu a další sledování ve čtvrtém terminálu.

```sh
python3 node/node.py run --data ~/.local/share/cath-mainnet-b --p2p 39473 --rpc 39474 --zmq 39475
python3 node/node.py follow --rpc 39474 --node b
```

Pokud na svém poolu vytěžíš kolo, druhá replika je musí také získat. Pro přebírání kol z lokálního uzlu A na B a z B na A spusť také oba příkazy níže, každý v samostatném terminálu. Při změně větve provede uzel kontrolu práce. Na obou replikách může současně běžet sledování externího protějšku. U samostatného provozovatele musí nová kola někdo také odebírat zvenčí.

```sh
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39471 --target-port 39474 --follow
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39474 --target-port 39471 --follow
```

Pro příchozí čtení vystav u svého poskytovatele pouze soubory `node/https-peer/native-peer.php` a `network.php` za HTTPS s PHP a povoleným čtením HTTP přes streamy. V prostředí tohoto endpointu nastav `CATH_NETWORK=mainnet`, `CATH_NODE_A_PORT=39471` a `CATH_NODE_B_PORT=39474`. Cizímu operátorovi předej URL končící na `native-peer.php`. Ve svém klientovi zadá `follow --peer https://jeho-protejsek.example/native-peer.php`; adresu příkladu nahradí tvojí skutečnou adresou. Dokud jiný uzel tvoje kola neodebírá, jednosměrný odběr z veřejného peeru je sám nerozšíří. Před připojením veřejných těžařů ověř stejný nový hash na nezávislém stroji.

[Veřejný uzel A](https://lajkto.eu/cath/mainnet/native-peer.php?node=a&action=tip) · [Veřejný uzel B](https://lajkto.eu/cath/mainnet/native-peer.php?node=b&action=tip) · [Nativní zdroje](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip)

## Podepsané aktualizace při spuštění

Pro vlastní repliku s OpenSSL 3 v `PATH` spusť `python3 node/node.py run --auto-update`. Přidej stejné volby `--bundle`, `--data` a porty jako obvykle. Spouštěč při startu načte [manifest CATH](https://lajkto.eu/cath/downloads/cath-node-updates-v1.json) a ověří jeho podpis a pořadové číslo. Kompatibilní vydání nejprve otestuje v dočasné databázi. Po úspěšném otevření hlavní sítě uloží ověřený spustitelný soubor do podadresáře `.node-updates`. Původní datový adresář zůstává stejný. Běžící replika zkontroluje aktualizace při svém příštím spuštění. Nasazení do existující služby systemd vyžaduje samostatnou konfiguraci.

Pro produkční službu se dvěma replikami je připraven [spouštěč výměny uzlů](../node/two_node_updates.py) a [časovač systemd](../node/systemd/). Před výměnou ověřuje podpis, kontrolní součet a shodu obou uzlů v potvrzeném bloku. Druhý uzel přepne po ověření prvního. Při chybě obnoví poslední ověřené vydání a další pokus čeká na novější pořadové číslo manifestu. Aktualizace s nekompatibilní databází vyžadují samostatné nasazení.
