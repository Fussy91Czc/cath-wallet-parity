# CATH Wallet 1.0.15

## Česky

Desktopové vydání pro Windows x64, Debian 13, Ubuntu 22.04+, Linux AppImage a Debian 11+ Legacy.

- Adresář známých příjemců uložený v šifrované peněžence.
- Soukromé textové zprávy a hlasové přílohy k platbám. Příjemce musí používat aktualizovanou peněženku a nejprve ji otevřít, aby zaregistroval schránku.
- Skutečný počet potvrzení v historii, oddělené neznámé nebo zastaralé údaje a obnova přerušeného odesílání bez vytváření druhé platby.
- Vlastní CATH uzel přímo z peněženky: ověřené stažení z GitHubu, kontrola podpisu a souborů, automatický start, obnova po pádu a možnost zastavení. Synchronizace ověřuje celá kola Holy Trinity Protocolu.
- Rozhraní ověřené při šířkách 320, 390 a 1180 pixelů; aktualizované české, anglické a německé texty.

Podepsaná Android verze zatím zůstává 1.0.6. Toto vydání neoznačuje nepodepsané APK jako instalovatelnou aktualizaci. Mobilní profily RandomX jsou připravovány v následující verzi.

Peněženka pro starší Linux a uzlový balík mají odlišné požadavky: Linuxový uzel vyžaduje glibc 2.38 a Boost 1.83. Android nemá v tomto vydání balík lokálního uzlu. Oba výchozí bootstrapy jsou provozované Lajkto; odolnost proti výpadku celého tohoto serveru vyžaduje dostupné komunitní uzly na jiných serverech a těžaře všech tří algoritmů.

Všechny zdejší soubory odpovídají ověřeným SHA-256 z oficiálního serveru. Kompletní zdrojový archiv obsahuje nativní část a rozhraní peněženky. Zdroj rozhraní je také v `wallet/android/`; tento historický název složky zahrnuje společné desktopové i Android zdroje.

## English

Desktop release for Windows x64, Debian 13, Ubuntu 22.04+, Linux AppImage and Debian 11+ Legacy. Adds an encrypted recipient address book, private text/audio payment attachments, actual transaction confirmation counts, durable payment recovery and a wallet-managed CATH node downloaded from a verified GitHub release. The node manager supports autorun, crash recovery, stop and full Holy Trinity Protocol round validation. Recipient messaging requires the recipient to update and open their wallet first.

Windows and Linux packaged-runtime checks passed, including three layout widths and native wallet create/store/reopen. Relevant tests covered payment recovery, address books, messages, node identity, peer synchronization and restart. Isolated native regtest confirmed synchronization and a payment after peer outage and restart. These checks do not claim a funded mainnet payment or physical Android-device test.

Android remains on signed version 1.0.6. New mobile RandomX profiles are a separate forthcoming version. The Linux node requires glibc 2.38 and Boost 1.83, even when the legacy wallet itself runs on an older distribution. An independent reachable community peer is required to survive an outage of the Lajkto bootstrap server. All three mining algorithms are required to advance the chain.

## Deutsch

Desktop-Version für Windows x64, Debian 13, Ubuntu 22.04+, Linux AppImage und Debian 11+ Legacy. Neu sind ein verschlüsseltes Empfängeradressbuch, private Text- und Audionachrichten zu Zahlungen, tatsächliche Bestätigungszahlen, dauerhafte Wiederaufnahme unterbrochener Zahlungen und ein von der Wallet verwalteter CATH-Knoten. Die Installation prüft die GitHub-Veröffentlichung, Signatur und Dateien. Autostart, Wiederanlauf nach einem Absturz, Stoppen und die Validierung vollständiger Holy-Trinity-Runden sind enthalten. Empfänger müssen ihre Wallet zunächst aktualisieren und öffnen.

Android bleibt bei der signierten Version 1.0.6. Mobile RandomX-Profile folgen separat. Das Linux-Knotenpaket benötigt glibc 2.38 und Boost 1.83. Für den Weiterbetrieb bei einem Ausfall des Lajkto-Servers werden erreichbare unabhängige Community-Knoten und Miner aller drei Algorithmen benötigt.
