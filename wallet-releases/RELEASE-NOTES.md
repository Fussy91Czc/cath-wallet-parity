# CATH Wallet 1.0.20

## Česky
- Společné vydání pro Android ARM64, Windows x64, Debian 13, Debian 11 Legacy, Ubuntu 22.04 a Linux AppImage.
- Celá dostupná historie transakcí, vyhledávání a filtry, příjemci odchozích plateb, vlastní přijímací adresa, poplatky, potvrzení, QR kódy a kopírování TXID.
- Povinná nativní kontrola adresy a sítě před přípravou platby. Neznámé údaje starých transakcí nebo veřejná adresa odesílatele stealth platby se nedoplňují odhadem.
- Desktop podporuje import adresy z QR obrázku, vizuální oznámení a vlastní zvuky.
- Android zachovává podpis verze 1.0.19 (stejný certifikát, schéma v2/v3). Windows a Debian 13: 9/9 cílených testů; Debian 11: 10/10. Ubuntu a AppImage byly ověřeny v kompatibilním Debian 11 prostředí.
- Aktualizace na fyzickém telefonu a skutečné přehrávání zvuku nebyly ověřeny. Starší Linux vyžaduje kompatibilní GStreamer pluginy. Jádro blockchainu, těžba a výplatní služby nebyly změněny.

## English
Unified wallet release with expanded transaction history, search/filter, known recipient addresses, native checksum/network validation, recipient QR, desktop QR image import and in-app notification sounds. All six distribution channels were built. Windows and Debian 13 passed 9/9 targeted tests, Debian 11 passed 10/10. Android retains its existing signing certificate; a physical-device upgrade has not been tested. Legacy Linux audio requires compatible GStreamer plugins; physical playback was not verified. No changes to chain consensus, mining or payouts.

## Deutsch
Gemeinsames Wallet-Release für alle sechs Plattformen mit vollständigem verfügbarem Zahlungsverlauf, Suche, Filtern, bekannten Empfängeradressen, nativer Adress- und Netzwerkprüfung, QR-Codes sowie Desktop-Benachrichtigungen. Windows und Debian 13: 9/9 Tests; Debian 11: 10/10. Android behält die bisherige Signatur. Ein Upgrade auf einem physischen Telefon und die physische Tonwiedergabe wurden nicht geprüft. Älteres Linux benötigt kompatible GStreamer-Module. Keine Konsens-, Mining- oder Auszahlungseingriffe.

Official downloads: https://lajkto.eu/cath/mainnet/#wallet
