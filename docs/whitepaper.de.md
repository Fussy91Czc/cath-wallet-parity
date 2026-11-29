# Catholic Coin
## Holy Trinity Protocol

Technisches Whitepaper · Entwurf zur Veröffentlichung · 28. November 2026

### 1. Eine Kette, drei Arbeitsnachweise

Catholic Coin (CATH) ist die native Währung des Projekts LajkTo. Eine gemeinsame Blockhistorie verbindet Miner für SHA-256d, Scrypt und RandomX. Die kleinste Recheneinheit beträgt 0,00000001 CATH. Die biblischen Namen des Protokolls gehören zugleich zur literarischen Welt der Biblia Catholica.

Eine volle Runde enthält in dieser Reihenfolge drei Blöcke, Vater (SHA-256d), Sohn (Scrypt) und Heiliger Geist (RandomX). Die Zielzeit pro Runde beträgt etwa 180 Sekunden. Der Knoten bindet die Vorlage für jeden Algorithmus an den gemeinsamen Vorgänger, den Zielwert und den Auszahlungsausgang. Er prüft den Arbeitsnachweis selbst und schreibt die Blöcke einer geschlossenen Runde in der festgelegten Reihenfolge fest.

Nach 180 Sekunden seit dem letzten Rundenschluss erlaubt der Konsens unter den Zeitregeln der Kette auch Runden mit zwei gültigen Algorithmen. Der Referenzpool fordert volle Runden an. Jeder Algorithmus hat eine eigene Schwierigkeitsanpassung. Dafür braucht der Knoten mindestens vier aufeinanderfolgende Zeitmessungen und speichert höchstens acht. Ab sechs Messwerten verwirft er beide Extremwerte.

### 2. Prüfung der Kette und Feiertage

Jede Replik lädt geschlossene Runden über HTTPS, prüft sie lokal und führt eine eigene Datenbank. Die Version der Konsensregeln ist 1. Der Synchronisierungsclient bevorzugt den Zweig mit der höheren kumulierten Arbeit. Bei Gleichstand entscheidet der niedrigere Hash des letzten Blocks. Die beiden offiziellen Repliken verwenden getrennte Datenbanken auf einem VPS. Weitere Betreiber können eigene Knoten betreiben und den gegenseitigen Abruf von Runden vereinbaren.

Die Feiertage folgen dem Median der Zeitstempel der Vorgängerkette in UTC. Die Schwierigkeit sinkt am 6. Januar um 18 %, am Ostersonntag um 25 % und an Allerseelen (2. November) sowie am 25. Dezember jeweils um 30 %. Die Regel gilt für alle drei Algorithmen.

### 3. Ausgabe und Staking

Der Genesisblock weist dem Gründer 150.000.000 CATH zu. Der Ausgang wird bei Höhe 60 frei. Die anfängliche Grundbelohnung beträgt 200 CATH pro Block. Die erste Halbierung erfolgt in Block 2.125.001, weitere folgen alle 2.125.000 Blöcke. Rundung auf atomare Einheiten und ein letzter Ausgleich ergeben insgesamt 850.000.000 CATH aus dem ursprünglichen Miningplan. Ab Block 74.375.002 folgen dauerhaft 7,5 CATH je Block. Die Gesamtmenge wächst dadurch weiter.

Staking wird ab Block 10.000 einschließlich aktiviert. Das Protokoll führt für Staking-Belohnungen eine eigene Reserve von 2.000.000.000 CATH. Ausgezahlte Beträge gelangen schrittweise in Umlauf. In einem getrennten Netz wurden eine signierte Einlage, eine vorzeitige Auszahlung, die Auszahlung bei Fälligkeit und ein Zweigwechsel erprobt. Die Sperrfrist richtete sich im Test nach der Kettenzeit.

### 4. Gefallene Engel, Mana und Karma

Das Himmelstor knüpft die Berechtigung für Mana an die RandomX-Schwierigkeit. Der Schwellenwert liegt bei 5.000.000.000 ab Höhe 144 bei 11 Messwerten. Eine Wallet signiert eine einmalige Anforderung des Pools. Der Knoten prüft die Arbeit anhand von Vorlage, Vorgänger, Zielwert und Miner-Adresse. Jeder bestätigte Nachweis kann einmal belohnt werden. Bei einem Zweigwechsel werden die betroffenen Ausgänge neu berechnet.

Pro Zyklus von 36 Monaten stehen bis zu 1.000.000 CATH zur Verfügung. Der Betrag wird schrittweise freigegeben. Unverbrauchtes Guthaben wird innerhalb des Zyklus übertragen und verfällt an dessen Ende. Der Arbeitssatz beträgt 0,00000050 CATH je 130.000 Einheiten erwarteter Arbeit. Karma wertet ab dem 20. Versuch bis zu 100 Versuche aus. Bei höchstens 40 % gültiger Arbeit ruht Mana, ab 50 % wird es wieder freigegeben. Die Aura umfasst sieben UTC-Tage. Zwei Testpools nutzten gemeinsame Datensätze. Der Austausch zwischen unabhängigen Betreibern und die Live-Übermittlung ausstehender Nachweise an die Wallet sind in Entwicklung.

### 5. Pool, SOLO und Auszahlungen

Beim gemeinsamen Mining beträgt die Poolgebühr 1 % der Blockbelohnung. Der Rest wird nach angenommener Arbeit für den jeweiligen Algorithmus in derselben Runde verteilt. Bei einem SOLO-Fund erhält der Finder 98 % der Belohnung für seinen Block, die Gebühr beträgt 2 %. Zwei Knoten bestätigen die Blöcke. Der Auszahlungsdienst prüft, ob die Mining-Ausgänge der Pool-Wallet gehören.

Sobald der letzte Block einer Runde 60 Bestätigungen erreicht, wird die Provision an die veröffentlichte Gebührenadresse des Gründers abgerechnet. Die Netzwerkgebühr trägt der Betreiber aus seiner Provision. Nettoguthaben sammeln sich je Adresse über Runden, Algorithmen und beide Modi. Ab 20 CATH wird das gesamte Nettoguthaben ausgezahlt. Die signierte Auszahlungsadresse des Pools ist für Abrechnungen bestimmt. Die Genesis-Zuteilung hat eine eigene Adresse und Freigabebedingung.

### 6. Nachweise und offene Punkte

Das öffentliche Testnetz überschritt die Höhen 63, 64 und 65 und bestätigte Auszahlungen. Bei einer getrennten Prüfung der Schwierigkeitsanpassung bestätigte ein zweiter Knoten 90 Runden und 270 Blöcke. Ein weiteres Testnetz übertrug 19,99999999 CATH in die nächste Runde. Nach einer weiteren atomaren Einheit wurden genau 20 CATH ausgezahlt. Alle drei Hauptnetz-Ports lieferten Aufgaben in beiden Modi. Am 28. November 2026 meldeten die beiden offiziellen Knoten Höhe 0. Die erste geschlossene Runde und die erste reife Auszahlung im Hauptnetz sind noch zu belegen.

Die Schlüssel bleiben bei den Wallet-Inhabern. Das physische Telefon des Gründers empfing 1,25 Testnet-CATH in Block 147. Eine Zahlung in beide Richtungen mit diesem Telefon ist noch zu dokumentieren. Das Projekt plant, 50 % der Einnahmen aus freiwilligen Diensten nach einer gegebenenfalls anfallenden Umsatzsteuer zu spenden. Zustimmungen der Empfänger und erfolgte Überweisungen sollen gesondert belegt werden.

## Identität und Nachweise

Genesis des Hauptnetzes `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`.

[Quellcode des Knotens](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip) · [Nachweis der Auszahlungsadresse](https://lajkto.eu/cath/mainnet/pool-payout-owner.json) · [Status des Hauptnetzes](https://lajkto.eu/cath/mainnet/)
