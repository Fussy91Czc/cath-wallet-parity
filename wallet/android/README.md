# CATH Wallet 1.0.2 pro Android

Mobilní peněženka pro hlavní síť Catholic Coin. Balíček pro ARM64 má název `eu.lajkto.cathwallet` a kód verze 102. Otevřením podepsaného APK aktualizuješ stávající aplikaci se všemi místními knihami.

- **Přehled nebo Přijmout → Moje peněženky** ukazuje uložené knihy už od první adresy. Klepnutím na **Přidat nebo obnovit peněženku** vytvoříš další knihu nebo obnovíš vlastní zálohu. Po přepnutí odemkneš vybranou knihu jejím heslem.
- **Těžba → Hlášky těžaře** uchovává v otevřené aplikaci posledních 50 zpráv s časem. Miner přebírá z poolu oznámení o potvrzených blocích, maně i svátcích. Přijatý podíl a potvrzený blok mají samostatné hlášky.
- **Přijmout** umožňuje vystavit příjmovou adresu s variabilním symbolem. Zadej 1 až 10 číslic, zvol **Vytvořit adresu s VS** a poté **Kopírovat adresu s VS**. V **Odeslat** lze přidat VS k běžné adrese nebo použít adresu s předvyplněným symbolem. V potvrzení platby i v historii se zachovají počáteční nuly. VS se přenáší v nativním krátkém šifrovaném identifikátoru platby.
- **Přijmout → Potvrdit vlastnictví adresy pro genesis** podepíše veřejný doklad právě otevřenou knihou. Zakladatelský výstup hlavní sítě v bloku 0 patří adrese končící na `5rnRuXH`. K podpisu stačí telefon.

## Sestavení

Projekt používá Qt 6.7.3, Android SDK, NDK r26b, CMake, Gradle a Java 17. Cílová architektura je arm64-v8a. V CMake nastav cesty `SODIUM_INCLUDE_DIR`, `SODIUM_LIBRARY`, `CATH_ANDROID_OPENSSL_DIR` a `CATH_ANDROID_WALLET_ENGINE`. Poslední cesta vede na nativní ARM64 jádro CATH Wallet RPC určené pro hlavní síť. Přiložené zdroje RandomX jsou v `vendor/randomx`. Po úpravě překladů spusť `lrelease` pro soubory v `translations`. Pokud používáš androiddeployqt v režimu aux-mode, před spuštěním Gradlu použij `tools/prepare_android.py`.

[Hlavní síť a stažení](https://lajkto.eu/cath/mainnet/) · [Pool a explorer](https://lajkto.eu/pool/cath.php?lang=cs)
