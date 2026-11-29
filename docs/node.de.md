# Einen CATH-Knoten betreiben

Voraussetzungen sind Ubuntu 24.04 x86_64 oder ein kompatibles Linux und Python 3.11+. Führe die Befehle aus dem Hauptverzeichnis dieses Pakets als gewöhnlicher Benutzer auf deinem eigenen Rechner aus.

```sh
python3 release/fetch.py node --dest downloads
tar -xzf downloads/CATH-Node-1.0.0-rc1-linux-x86_64.tar.gz
./CATH-Node-1.0.0-rc1/cath-node --version
python3 node/node.py run
```

Die Versionsausgabe enthält `CATH Native 1.0.0 (mainnet)`. Die Datenbank liegt standardmäßig in `~/.local/share/cath-mainnet`. Prüfe in einem zweiten Terminal die Identität und starte den Bezug geschlossener Runden über HTTPS. Der Client prüft die Blöcke lokal. Sein Synchronisierungsbericht zählt den Genesisblock mit. Der Befehl `check` gibt die bei null beginnende Blockhöhe aus.

```sh
python3 node/node.py check
python3 node/node.py follow --node a
```

Erwartet werden Genesis `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`, Regelversion 1 und Staking-Höhe 10000. Vergleiche den Hash der Kettenspitze mit dem [öffentlichen Knoten](https://lajkto.eu/cath/mainnet/native-peer.php?node=a&action=tip). Der Daemon bindet an Loopback. Im Offline-Modus übernimmt der HTTPS-Client den Transport. Beende die Vordergrundprozesse mit Strg+C. Für die Fortsetzung verwende dasselbe Datenverzeichnis.

Ein Pool benötigt eine zweite, unabhängige Datenbank. Starte die folgenden Prozesse in getrennten Terminals. Die beiden letzten übertragen lokal gefundene Runden in beide Richtungen. Der Abruf von externen Peers kann parallel laufen.

```sh
python3 node/node.py run --data ~/.local/share/cath-mainnet-b --p2p 39473 --rpc 39474 --zmq 39475
python3 node/node.py follow --rpc 39474 --node b
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39471 --target-port 39474 --follow
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39474 --target-port 39471 --follow
```

Damit andere Knoten deine Runden abrufen können, stelle die zwei Dateien in `node/https-peer/` per HTTPS mit PHP und aktivierten HTTP-Streams (allow_url_fopen) bereit. Setze für den Endpunkt `CATH_NETWORK=mainnet`, `CATH_NODE_A_PORT=39471` und `CATH_NODE_B_PORT=39474`. Übergib die URL mit der Endung `native-peer.php` an einen Partner. Dieser startet seinen Client mit `--peer DEIN_HTTPS_ENDPUNKT`. Der Bezug offizieller Runden allein verteilt deine eigenen Funde noch nicht. Prüfe die Übernahme einer eigenen Runde auf einem externen Knoten, bevor du den Pool für Miner öffnest. Die native RPC-Schnittstelle bleibt lokal.

## Signierte Aktualisierungen beim Start

Für eine Replik mit OpenSSL 3 im `PATH` verwende `python3 node/node.py run --auto-update`. Verwende weiterhin dieselben Optionen für `--bundle`, `--data` und die Ports. Beim Start prüft der Starter die Signatur und Seriennummer des [CATH-Manifests](https://lajkto.eu/cath/downloads/cath-node-updates-v1.json). Kompatible Versionen testet er zuerst mit einer temporären Datenbank. Sobald die Mainnet-RPC bereit ist, speichert er die geprüfte Programmdatei im Unterverzeichnis `.node-updates`. Das Datenverzeichnis bleibt gleich. Eine laufende Replik prüft beim nächsten Start auf neue Versionen. Ein bestehender systemd-Dienst benötigt eine separate Konfiguration.

Für die Produktionsumgebung mit zwei Repliken stehen der [Updater für gestaffelte Neustarts](../node/two_node_updates.py) und der [systemd-Timer](../node/systemd/) zur Verfügung. Der Updater prüft die Signatur, die Prüfsumme und einen gemeinsamen bestätigten Block. Die zweite Replik startet nach der erfolgreichen Prüfung der ersten neu. Bei einem Fehler stellt er die vorherige Version wieder her und wartet auf eine höhere Seriennummer.
