# CATH Wallet 1.0.40 · vydání a kvalifikace všech platforem

## Stav k 11. 12. 2026

Zdroj opravy `1ec28b3da019fe2a5653c4b36ce132670911c026` byl sloučen do hlavní větve v [PR #31](https://github.com/Fussy91Czc/cath-wallet-parity/pull/31), merge `02cd0de7fdf87862cc436204970bda06c8303a95`. Oprava je součástí společného Qt řadiče migrace. Android ARM64 **1.0.40 je veřejně vydán**, má ověřený podepsaný balíček, úspěšný instalační test a oficiální aktualizátor jej nabízí v CS, EN a DE. [Doklad publikace](publication-receipt.json). [Oficiální APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.40.apk) · [SHA-256](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.40-SHA256SUMS.txt). Windows a Linux nadále používají ověřené veřejné balíčky 1.0.38, dokud nové platformové balíčky neprojdou vlastní kvalifikací.

| Platforma | Stav kandidáta 1.0.40 |
|---|---|
| Android ARM64 | veřejně vydán; 7/7 instalačních kontrol, podepsané APK |
| Windows x64 | společný zdroj opraven, kvalifikace balíčku nutná |
| Ubuntu 22.04 DEB | společný zdroj opraven, kvalifikace balíčku nutná |
| Debian 13 DEB | společný zdroj opraven, kvalifikace balíčku nutná |
| Debian 11 Legacy | společný zdroj opraven, kvalifikace balíčku nutná |
| Linux AppImage | společný zdroj opraven, kvalifikace balíčku nutná |

[Release notes CZ/EN/DE](../../Android-1.0.40-Release-Notes.md)

## Co se změnilo

Po návratu k dlouhému plánu se skutečný potvrzený počet a transakce čekající v poolu znovu ověří; neověřený stav není 0/38. Jiná platba či staking schválený plán nevymaže, ale bezpečně jej pozastaví. Zachová se původní přesně podepsaný plán a žurnál. Po odemčení pokračovat v již schváleném plánu, nikoli vytvářet druhý. Plány z 1.0.38, které nikdy nebyly uloženy, nelze rekonstruovat.

## Důkazy

- [Ověření Android instalace](release-install-gate.json): 28/28 kroků, 7/7 kontrol. Identita instalace, šifrovaná peněženka, heslo, adresa, kontakt a odemčení GUI zachovány. Emulátor ukončen.
- [Regrese](regression-tests.json): 48 kontrol řadiče, 13 kontrol žurnálu, 1 historický test plného disku přeskočen. 38 dávek a dva restarty bez dvojího odeslání.
- [Sestavení a podpis](android-build.json), [rozvržení](layout-qualification.json): 390/900/1100 px, CS/EN/DE.
- APK SHA-256 `0e46b21349bd799a3876db0258a65685410121fe90f3d1beba910a325fb85293`, 47 153 329 bajtů; původní certifikát `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`.

Testy proběhly na izolované peněžence bez skutečných prostředků; fyzický telefon, plný HTTPS instalační tok uvnitř aplikace ani nová funded migrace nebyly testovány. Genesis, konsenzus, staking od bloku 10000, klíče a skutečné prostředky nebyly změněny.

EN: Shared PQ migration repair; Android 1.0.40 is publicly available, and passed all seven isolated in-place installation checks. Desktop packaging and upgrade qualification are separate. DE: Gemeinsame PQ-Migrationskorrektur; Android 1.0.40 ist veröffentlicht, alle sieben isolierten Installationsprüfungen sind bestanden. Desktop-Pakete benötigen eine eigene Freigabe.
