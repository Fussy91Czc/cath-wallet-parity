# CATH Wallet 1.0.40 · vydání a kvalifikace všech platforem

## Stav k 11. 12. 2026

Zdroj opravy `1ec28b3da019fe2a5653c4b36ce132670911c026` byl sloučen do hlavní větve v [PR #31](https://github.com/Fussy91Czc/cath-wallet-parity/pull/31), merge `02cd0de7fdf87862cc436204970bda06c8303a95`. Oprava je součástí společného Qt řadiče migrace. Android ARM64 1.0.40 má ověřený podepsaný balíček a úspěšný instalační test. Veřejná publikace a výběr aktualizace se dokládají samostatným záznamem publikace. Windows a Linux nadále používají ověřené veřejné balíčky 1.0.38, dokud nové platformové balíčky neprojdou vlastní kvalifikací.

| Platforma | Stav kandidáta 1.0.40 |
|---|---|
| Android ARM64 | 7/7 instalačních kontrol, podepsané APK |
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

EN: Shared PQ migration repair; the Android candidate passed all in-place installation checks. Desktop packaging and upgrade qualification are separate. DE: Gemeinsame PQ-Migrationskorrektur; Android-Installation geprüft, Desktop-Pakete benötigen eigene Freigabe.
