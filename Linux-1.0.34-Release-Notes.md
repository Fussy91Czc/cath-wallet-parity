# CATH Wallet 1.0.34 — Linux preview

## Česky

Linuxová oprava doplňuje **Pokračovat další dávkou** do postkvantové migrace,
stejně jako vydaný Android 1.0.34. Jakmile jsou všechny dříve odeslané
transakce potvrzené, lze připravit další dávku také po ukončeném nebo
pozastaveném běhu migrace. Peněženka znovu ověří potvrzení a připraví nový náhled.
Částku a poplatek každé další dávky schvaluješ samostatně. Samotná příprava,
kontrola potvrzení ani zrušení náhledu žádnou transakci neodesílá. Původní
historie převodů a schválené limity zůstávají zachované.

Balíčky jsou určené pro **Ubuntu 22.04 amd64**, **Debian 11 Legacy x86_64**
a **Linux AppImage x86_64**. Zachovej stávající peněženku, data a zálohu.
Ubuntu aktualizuje nainstalovaný DEB; u přenosného archivu a AppImage se mění
programový balíček a používají se dosavadní data peněženky. Aktualizátor
desktopové peněženky otevře odkaz ke stažení; instalaci potvrzuje uživatel.

**Po schválení nové migrační dávky nepřecházej na starší verzi aplikace.**
Nově schválená dávka může vytvořit migrační historii ve formátu v2, který
starší aplikace neumějí číst. Pouhé otevření historie nebo příprava náhledu
původní záznam v1 nepřepisuje.

Tato oprava nepřidává soukromou PQ migraci ani společnou platbu z běžného
a PQ zůstatku. Skutečné prostředky se převádějí až po tvém samostatném
schválení a potvrzení sítí. Windows má vlastní nevydaný kandidát 1.0.34;
jeho veřejný aktualizační kanál zůstává na 1.0.31. Debian 13 má nadále
[samostatné bezpečnostní pozastavení](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.33/Debian13-security-hold.md).

## English

This Linux preview carries the same migration-batch continuation repair as
Android 1.0.34. **Continue with another batch** is available once every previously
submitted transaction is confirmed, including after a stopped or paused
migration run. Preparing another preview checks those confirmations again.
Each further batch has its own amount/fee
preview and approval. Preparation, confirmation checks and cancellation do not
submit a transaction, and a new approval cannot replay an earlier transfer.

The original keys, address, password, contacts and wallet data remain in their
existing locations. The public native RPC and all bundled runtime libraries,
resources and licence notices are retained from the exact published Linux
1.0.33 packages. The shared GUI changes; Debian package version metadata,
the Legacy archive's top-level versioned directory and the AppImage's embedded
digest also identify the new package. No blockchain, genesis, staking schedule,
activation height or native protocol is changed.

### Upgrade and compatibility

- Ubuntu 22.04: install the new DEB as an update to the existing package.
- Debian 11 Legacy: extract into a new program directory and run
  `./run-cath-wallet.sh`; retain the existing wallet data.
- AppImage: replace the program file with the verified new AppImage and retain
  existing wallet data. Qualification uses **extract-and-run; FUSE mounting is
  not covered**.

The desktop updater delegates a download URL to the operating system. It is
not a silent desktop installer. The actual old application is used in the
upgrade checks; the browser boundary is recorded by a test helper, which
fetches the complete selected file over a private HTTPS fixture and installs
or replaces that exact download. Host trust stores and production wallets are
not used by those isolated runs.

**Do not downgrade after approving a new migration batch.** A new approval can
atomically add a v2 journal containing prior history and original limits.
Older applications cannot read v2. Reading a v1 journal or preparing a preview
does not convert it. A reversible website deployment is separate from wallet
journal compatibility.

### Build and verification scope

The GUI is built from commit
[`0216ee347155699b2cfe88f0766c66857ae84d78`](https://github.com/Fussy91Czc/cath-wallet-parity/commit/0216ee347155699b2cfe88f0766c66857ae84d78),
whose 615 GUI source files match the Android .34 implementation. The Debian 11
toolchain uses GCC 10.2.1, Qt 6.7.3, CMake 3.31.6 and retained OpenSSL 3.5.10
static crypto. Separate Legacy and portable builds retain their correct update
channels. The final executables contain no build-machine RPATH/RUNPATH.

Selected tests cover the migration journal and scan, production profile policy,
PQ signatures, update-channel selection, the migration interface in CS/EN/DE,
and the real migration controller with synthetic RPC responses. The complete
serialized packages are compared with the pinned public .33 baselines,
including file identities, permissions, ownership, links and native RPC.

The update qualification uses **new empty synthetic wallets**. It checks .33
package selection, complete download, installation/portable replacement,
unchanged key bytes and file identity, address/contact retention and original
password, followed by the normal .34 GUI and independent review of its original
screenshots. It does not establish a funded migration, a private PQ payment,
every historical installation path or a physical-device/GPU compatibility
matrix. The shared stable GitHub release remains **1.0.27**; this is a separate
Linux prerelease.

### Exact Linux artifacts (SHA-256)

| Package | SHA-256 |
| --- | --- |
| CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb | `a63d01f76170197a5a8dbee913086a85d94bf9edfbc8fb161b8ec7aadab3922a` |
| CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz | `51df7be16e78887746b43f8118a21f9fc507a866245dd616e920098cf0db5040` |
| CATH-Wallet-1.0.34-Linux-x86_64.AppImage | `8146ceca6f49e95199c2aa3e1ec95eae43b39ed166b877b6ef1e562e69e424fa` |

Full receipts, hashes, original screenshots and current publication status are
in [wallet-releases/1.0.34/STATUS.md](https://github.com/Fussy91Czc/cath-wallet-parity/blob/main/wallet-releases/1.0.34/STATUS.md).

## Deutsch

Die Linux-Version ergänzt **Mit einer weiteren Übertragung fortfahren** für
die Post-Quanten-Migration. Sobald alle zuvor gesendeten Transaktionen bestätigt
sind, kann die Migration auch nach einem beendeten oder pausierten Lauf mit
einer neuen Übertragung fortgesetzt werden. Die bisherigen Bestätigungen werden
erneut geprüft und eine neue Vorschau vorbereitet. Jede weitere Übertragung benötigt eine eigene Bestätigung
von Betrag und Gebühr. Vorbereitung und Abbruch senden keine Transaktion.
Der bisherige Verlauf und die ursprünglichen Limits bleiben erhalten.

Unterstützt werden Ubuntu 22.04 amd64, Debian 11 Legacy x86_64 und Linux
AppImage x86_64. Vorhandene Wallet-Daten und Sicherungen behalten. Die
Desktop-Wallet öffnet den Download-Link; die Installation beziehungsweise
der Austausch des portablen Programms erfolgt anschließend durch den Nutzer.
AppImage wurde im Extract-and-run-Modus geprüft, nicht mit FUSE.

**Nach der Bestätigung einer neuen Migrationsübertragung keine ältere
Anwendungsversion installieren:** Das neue Verlaufsformat v2 wird von älteren
Versionen nicht gelesen. Das bloße Öffnen der bisherigen Historie oder das
Vorbereiten einer Vorschau ändert den alten v1-Datensatz nicht.

Die Update-Prüfung verwendet leere Test-Wallets. Private PQ-Migration und
kombinierte Zahlungen aus regulären und PQ-Guthaben sind nicht Teil dieser
Korrektur. Der Windows-Kanal bleibt auf 1.0.31, Debian 13 bleibt ausgesetzt.
