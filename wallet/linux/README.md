# CATH Wallet 1.0.4 pro Debian 11

Přenosná peněženka pro Debian 11 amd64 s glibc 2.31 a grafickým prostředím X11. Rozbal celý archiv do vlastní složky a spusť `./run-cath-wallet.sh`. Balík nevyžaduje práva správce. K připojení k hlavní síti musí mít systém aktuální certifikáty (`ca-certificates`). Pro lokální nahrávání a přehrávání potřebuje systém zvukové zařízení a balíčky `gstreamer1.0-plugins-base`, `gstreamer1.0-plugins-good` a `gstreamer1.0-pulseaudio`.

V kapitole **Těžba** vyber společnou těžbu nebo SOLO, počet vláken a procento vytížení CPU. Odemkni peněženku, jejíž hlavní adresu chceš použít pro výplatu. Na Debianu vyhledej aktualizaci přes **Nastavení**. Peněženka hlídá vydání pro Debian 11 a nabídne stránku s balíkem ke stažení.

Záloha 25 slov obnovuje adresu CATH na hlavní síti. Při přechodu z jiné peněženky původní data nemaž. Do nové peněženky na důvěryhodném počítači obnov existující adresu pomocí vlastní zálohy.

V Nastavení můžeš zapnout spuštění peněženky při přihlášení do systému a automatický start těžby. Po odemčení si peněženka zapamatuje veřejnou adresu pro těžbu. Zpovědnice je veřejný globální chat pro CATH.

## Debian 11 x86_64 in English

Extract the archive and run `./run-cath-wallet.sh` from an X11 desktop. No administrator privileges are required. Install the Debian CA certificates package to use the HTTPS mainnet gateway. Select shared or SOLO RandomX mining in **Mining**, then set the thread count and CPU limit.

## Debian 11 x86_64 auf Deutsch

Das Archiv vollständig entpacken und `./run-cath-wallet.sh` in einer X11-Desktopumgebung starten. Administratorrechte sind nicht erforderlich. Für die HTTPS-Verbindung zum Hauptnetz werden aktuelle CA-Zertifikate benötigt. In **Mining** stehen gemeinsames Mining und SOLO sowie die Einstellung der CPU-Threads und CPU-Auslastung zur Verfügung.

## Zdroje a licence

[CATH Wallet](https://github.com/Fussy91Czc/cath-wallet-parity/tree/main/wallet/android) · [Nativní jádro](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip). Licence CATH je BSD 3-Clause. Podmínky nativních a dalších použitých součástí jsou ve složce `licenses/`. Knihovny Qt jsou dynamické a lze je nahradit ABI kompatibilní sestavou.

Zdroje grafického rozhraní sestav na Debianu 11 pomocí Qt 6.7.3 a `-DCATH_LINUX_LEGACY=ON`. Nativní zdrojový balík poskytuje cíl `wallet_rpc_server`. Sestav ho s `-DCATH_NETWORK=mainnet`. Skript `pack-legacy.py` sestavuje distribuci z těchto dvou binárek, Qt, OpenSSL 3 a balíků Debianu použitých při kompilaci.
