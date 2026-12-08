# CATH Wallet Desktop 1.0.31 — preview

## Čeština
- Windows x64, Debian 13, Ubuntu 22.04, Linux AppImage a samostatný **Debian 11 Legacy x86_64**. Vyber balíček pro svůj systém, stávající peněženky nemaž.
- Lokální explorer ve Vlastním uzlu vyhledává v ověřeném místním CATH uzlu, bez posílání dotazů na web.
- Windows prošel startem aplikace, testem shodné adresy a šifrovaných klíčů z testovací peněženky 1.0.27 a startem spravovaného nativního uzlu. Windows EXE není podepsaný Authenticode.
- Linux balíčky spustily rozhraní v izolovaných testovacích systémech. AppImage testován po rozbalení, nikoli přes FUSE. Fyzické audio zařízení ani počítač příjemce nebyly testovány. Legacy je pro starší Linux; nerozbaluje se přes data walletky.
- Použij vestavěnou kontrolu aktualizací a potvrď instalaci své varianty. Stabilní 1.0.27 zůstává k dispozici. Žádné změny uzlů, konsenzu, soukromé PQ ani reálných zůstatků.

## English
- Windows x64, Debian 13, Ubuntu 22.04, Linux AppImage and a separate **Debian 11 Legacy x86_64** build. Choose the correct package and keep existing wallets intact.
- The local explorer reads only the verified node on the device.
- Windows startup, a disposable 1.0.27 wallet opening with the same address/key file, and managed native node startup were tested. The Windows EXE does not have an Authenticode signature.
- Linux packages opened in isolated environments. AppImage was tested unpacked, not through FUSE. Physical audio hardware and recipient hardware were not tested.
- This is a desktop preview; stable 1.0.27 remains available. No network, consensus or private PQ activation changes.

## Deutsch
- Windows x64, Debian 13, Ubuntu 22.04, Linux AppImage und getrennt **Debian 11 Legacy x86_64**. Das passende Paket wählen und vorhandene Wallet-Daten behalten.
- Der lokale Explorer liest ausschließlich den verifizierten lokalen CATH-Knoten.
- Windows-Start, Öffnen einer Test-Wallet aus 1.0.27 mit gleicher Adresse und Schlüsseldatei sowie der Start des verwalteten Knotens wurden geprüft. Windows-EXE ohne Authenticode-Signatur.
- Linux-Pakete starteten in isolierten Umgebungen. AppImage wurde entpackt getestet, nicht über FUSE. Physische Audiogeräte und der Rechner des Empfängers wurden nicht getestet.
- Desktop-Vorschau; die stabile 1.0.27 bleibt verfügbar. Keine Änderungen an Netzwerk, Konsens oder privater PQ-Aktivierung.

Compiled preview binaries are verified by the attached SHA-256 list. The release tag records these publication notes, not a reproducible snapshot of the separate reviewed build workspace. [BSD 3-Clause license](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/LICENSE).
