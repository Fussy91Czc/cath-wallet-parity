# Einen eigenen Pool betreiben

Starte auf dem eigenen Linux-Server zwei Hauptnetz-Knoten mit getrennten Datenbanken. Richte den gegenseitigen lokalen Rundenabruf ein und vereinbare mit einem externen Peer, dass er deine Runden abruft. Die [Knotenanleitung](../docs/node.de.md) enthält die Befehle. Erforderlich sind Python 3.11+, libsodium und libnettle. Die mitgelieferte Gebührenregel zahlt 1 % bei gemeinsamen Funden und 2 % bei SOLO an die veröffentlichte Gebührenadresse des CATH-Gründers. Jeder Betreiber erstellt seine eigene Auszahlungs-Wallet direkt auf seinem Server.

Baue das CMake-Ziel `simplewallet` aus dem geprüften Archiv `core-source` mit `CATH_NETWORK=mainnet`. Kopiere `build/bin/lajkto-wallet-cli` nach `build/bin/cath-wallet-cli` und prüfe Version und SHA-256. Baue außerdem das Ziel `randomx` mit `BUILD_SHARED_LIBS=ON`. Die [vollständigen Build-Befehle](README.md) sind sprachunabhängig. Kopiere `pool/operator.example.json` nach `pool/operator.local.json`. Trage die Prüfsumme des geprüften Signierprogramms, die Bibliothekspfade, lokale Knotenports und den Pfad für öffentliche Statistiken ein. Relative Pfade beziehen sich auf die Konfigurationsdatei.

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py serve --config pool/operator.local.json
```

Starte in einem weiteren Terminal auf demselben Server `python3 pool/cath_pool.py payouts --config pool/operator.local.json`. Wiederholtes Einrichten bestätigt dieselbe Wallet. Die Signatur bindet Wallet, Gebührenadresse, Gebühren und Genesis. Sichere die privaten Laufzeitdaten und die Abrechnung gemeinsam. Veröffentliche nur Statistiken, öffentlichen Eigentumsnachweis und Webdateien. Trage den eigenen Host, Datenpfad, Peer und die URL des Nachweises in `web/pool-config.json` ein. Gib nach erfolgreichem gegenseitigem Rundenaustausch das vorgesehene Stratum-Interface frei.

Für SHA-256d gilt Port 43433, für Scrypt 43434 und für RandomX (XMRig rx/0) 43435. Als Login dient die eigene CATH-Hauptnetzadresse mit optionalem Worker-Namen. Passwort `x` wählt den gemeinsamen Pool, `solo` den SOLO-Modus. Der Betreiber trägt die Netzwerkgebühr aus der Provision. Nettoguthaben werden bis mindestens 20 CATH über Modi, Algorithmen und Runden zusammengeführt. Die Abrechnung beginnt mit 60 Bestätigungen des letzten Blocks einer Runde.
