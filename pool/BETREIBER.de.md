# Einen eigenen Pool betreiben

## Mining-Hotfix 1.1.3 und Werkzeugversionen

Der [Mining-Hotfix 1.1.3](MINING-HOTFIX-1.1.3.md) aktualisiert Stratum in einem bestehenden Kit; die Auszahlungsimplementierung bleibt erhalten. Prüfe vor dem Anwenden die ursprünglichen Dateiprüfsummen gemäß der Anleitung.

Bei einer Neuinstallation verwendet dieser Installer die bereits veröffentlichte Knotenversion **1.1.0**. Signier-Wallet und RandomX werden weiterhin aus dem getrennt festgelegten Archiv `CATH-1.0.0-rc1-source.zip` gebaut: Die Wallet-CLI muss `CATH Native 1.0.0 (mainnet)`, der Knoten `CATH Native 1.1.0 (mainnet)` melden. Die älteren Signierquellen ersetzen den Knoten nicht. Das Linux-Knotenarchiv enthält Laufzeitbibliotheken und benötigt glibc 2.38 oder neuer; empfohlen bleibt Ubuntu 24.04 x86_64.

Eine vorhandene `pool/operator.local.json` bleibt erhalten; der Installer beendet sich dann sofort. Er aktualisiert damit weder bestehende Knotenpfade noch Dienste. Der Hotfix erhält Laufzeitdaten, Auszahlungskonfiguration und Ledger. Prüfe bei bestehenden Installationen vor Verwendung des neuen Paketpfads, dass beide Replikate bereits Knoten 1.1.0 ausführen.

### Auszahlungsregeln

Das portable Kit behält sein Minimum von **20 CATH** und die rundenweise Abrechnung ohne stündlichen Zeitplan. Der offizielle LAJKTO-Pool verwendet separat ein Minimum von **100 CATH = 10000000000 Atomen**, neue Chargen alle **3600 Sekunden**, Wiederholungen ursprünglicher offener Transaktionen alle **20 Sekunden** und Aufholchargen mit höchstens **32 Runden**. Beide prüfen die Reife nach **60 Bestätigungen auf beiden Replikaten**. Dieser Mining-Hotfix übernimmt diese separate stündliche Auszahlungspolitik nicht in das portable Kit.

## Schnellinstallation für Ubuntu 24.04 x86_64

Installiere die Build-Abhängigkeiten im entpackten Kit. Führe den zweiten Befehl als Betreiber aus. Er prüft den Download der Quellen und des Knotens, baut die lokale Signier-Wallet und RandomX und legt die Konfiguration an. Bei erneuter Ausführung bleiben vorhandene Einstellungen erhalten.

```sh
sudo apt-get install python3 ca-certificates unzip build-essential cmake ninja-build git pkg-config libboost-system-dev libboost-filesystem-dev libboost-thread-dev libboost-chrono-dev libboost-regex-dev libboost-serialization-dev libboost-program-options-dev libboost-date-time-dev libboost-locale-dev libssl-dev libsodium-dev libzmq3-dev libunbound-dev libusb-1.0-0-dev libhidapi-dev libreadline-dev libunwind-dev libexpat1-dev nettle-dev
python3 scripts/install-operator.py
```

Starte beide Knoten in eigenen Terminals. Verwende den folgenden Paketpfad für die beiden Knoten und die gegenseitigen Follower in der Knotenanleitung. Richte anschließend die Auszahlungs-Wallet ein und starte Stratum und Auszahlungen.

```sh
BUNDLE=operator-tools-node-1.1.0/CATH-Node-1.1.0
python3 node/node.py run --bundle "$BUNDLE"
```

[API, RPC & Stratum (EN)](../docs/pool-integration.en.md)

Starte auf dem eigenen Linux-Server zwei Hauptnetz-Knoten mit getrennten Datenbanken. Richte den gegenseitigen lokalen Rundenabruf ein und vereinbare mit einem externen Peer, dass er deine Runden abruft. Die [Knotenanleitung](../docs/node.de.md) enthält die Befehle. Erforderlich sind Python 3.11+, libsodium und libnettle. Die mitgelieferte Gebührenregel zahlt 1 % bei gemeinsamen Funden und 2 % bei SOLO an die veröffentlichte Gebührenadresse des CATH-Gründers. Jeder Betreiber erstellt seine eigene Auszahlungs-Wallet direkt auf seinem Server.

Baue das CMake-Ziel `simplewallet` aus dem geprüften Archiv `core-source` mit `CATH_NETWORK=mainnet`. Kopiere `build/bin/lajkto-wallet-cli` nach `build/bin/cath-wallet-cli` und prüfe Version und SHA-256. Baue außerdem das Ziel `randomx` mit `BUILD_SHARED_LIBS=ON`. Die [vollständigen Build-Befehle](README.md) sind sprachunabhängig. Kopiere `pool/operator.example.json` nach `pool/operator.local.json`. Trage die Prüfsumme des geprüften Signierprogramms, die Bibliothekspfade, lokale Knotenports und den Pfad für öffentliche Statistiken ein. Relative Pfade beziehen sich auf die Konfigurationsdatei.

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py serve --config pool/operator.local.json
```

Starte in einem weiteren Terminal auf demselben Server `python3 pool/cath_pool.py payouts --config pool/operator.local.json`. Wiederholtes Einrichten bestätigt dieselbe Wallet. Die Signatur bindet Wallet, Gebührenadresse, Gebühren und Genesis. Sichere die privaten Laufzeitdaten und die Abrechnung gemeinsam. Veröffentliche nur Statistiken, öffentlichen Eigentumsnachweis und Webdateien. Trage den eigenen Host, Datenpfad, Peer und die URL des Nachweises in `web/pool-config.json` ein. Gib nach erfolgreichem gegenseitigem Rundenaustausch das vorgesehene Stratum-Interface frei.

Für SHA-256d gilt Port 43433, für Scrypt 43434 und für RandomX (XMRig rx/0) 43435. Als Login dient die eigene CATH-Hauptnetzadresse mit optionalem Worker-Namen. Passwort `x` wählt den gemeinsamen Pool, `solo` den SOLO-Modus. Der Betreiber trägt die Netzwerkgebühr aus der Provision. Nettoguthaben werden bis mindestens 20 CATH über Modi, Algorithmen und Runden zusammengeführt. Die Abrechnung beginnt mit 60 Bestätigungen des letzten Blocks einer Runde.
