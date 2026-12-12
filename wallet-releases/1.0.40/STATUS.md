# CATH Wallet 1.0.40 · vydáno všech šest platforem

**Veřejný stav k 12. 12. 2026: 6/6.** [Oficiální stažení a aktualizace](https://lajkto.eu/cath/mainnet/) nabízí Android, Windows, Ubuntu 22.04, Debian 13, Debian 11 Legacy a Linux AppImage ve verzi **1.0.40**. Výběr každého kanálu byl ověřen v češtině, angličtině a němčině a přesné veřejné balíčky byly celé staženy a porovnány se SHA-256.

**GitHub Releases 1.0.40:** [Všech šest balíčků / all six packages / alle sechs Pakete](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-v1.0.40-preview) · ověřená shoda SHA-256 s oficiálním LAJKTO / verified against official downloads / SHA-256-Abgleich mit LAJKTO. Vydání je označeno jako prerelease; historický stable tag 1.0.27 nebyl přepsán.


| Platforma | Veřejná verze | Ověření přechodu |
|---|---|---|
| Android ARM64 | 1.0.40 | 1.0.39 → 1.0.40, 7/7 izolovaných instalačních kontrol |
| Windows x64 | 1.0.40 preview | offline RPC přechod 1.0.38 → 1.0.40, zachování peněženky, GUI layout; plný interaktivní Windows upgrade neověřen |
| Ubuntu 22.04 DEB | 1.0.40 | skutečná izolovaná aktualizace 1.0.38 → 1.0.40 |
| Debian 13 DEB | 1.0.40 | skutečná izolovaná aktualizace 1.0.38 → 1.0.40 |
| Debian 11 Legacy | 1.0.40 | izolované stažení a náhrada programu 1.0.38 → 1.0.40 |
| Linux AppImage | 1.0.40 | izolované stažení a náhrada 1.0.38 → 1.0.40, extract-and-run, nikoli FUSE |

## Změny

Společný Qt řadič obnoví skutečný potvrzený počet transakcí a čekající převod v poolu po návratu k dlouhému PQ plánu. Jiná platba nebo staking již nesmaže uložený schválený plán: bezpečně jej pozastaví. Po odemčení lze pokračovat v již schváleném plánu. Nevytvářejte nový plán, pokud původní stále existuje. Plány z 1.0.38, které nikdy nebyly uloženy, nelze rekonstruovat.

Android aktualizujte přes původní instalaci. Desktopový aktualizátor nabídne oficiální balíček pro daný systém; instalace či výměna programu je ruční. Před ní ověřte zálohu, zavřete peněženku a zachovejte její data. Windows ZIP nemá podpis Authenticode. Nativní RPC, genesis, konsenzus, staking a skutečné prostředky se neměnily.

## Zdroje, přesné balíčky a výsledky

- Společný sestavený zdroj: `1ec28b3da019fe2a5653c4b36ce132670911c026`, [PR #31](https://github.com/Fussy91Czc/cath-wallet-parity/pull/31), merge `02cd0de7fdf87862cc436204970bda06c8303a95`.
- Android: [CZ/EN/DE poznámky](../../Android-1.0.40-Release-Notes.md), [instalační test](release-install-gate.json), [sestavení a podpis](android-build.json), [publikace](publication-receipt.json). Certifikát zachován. 7/7 kontrol; nebyl znovu proveden celý instalační tok uvnitř aplikace ani test na fyzickém telefonu.
- Linux: [CZ/EN/DE poznámky](../../Linux-1.0.40-Release-Notes.md), [kvalifikace všech čtyř balíčků](linux-qualification.json), [publikace](linux-publication-receipt.json). V izolovaném TLS testu staré GUI otevřelo správnou URL; úplný soubor stažen, nainstalován/nahrazen, zachovány klíče, heslo, adresa a kontakt, nové GUI odemčeno. AppImage testován bez FUSE.
- Windows: [CZ/EN/DE poznámky](../../Windows-1.0.40-Release-Notes.md), [kvalifikace](windows-qualification.json), [publikace a ověření všech šesti kanálů](windows-publication-receipt.json). 48/48 regresních kontrol řadiče včetně 38 dávek a restartů, 5/5 vybraných CTest sad, kontrola skutečného NTFS DACL, offline RPC přechod, layout a Defender. Původních 9 chyb bylo na unixovém testu oprávnění pod NTFS; opravený test kontroluje přístup k obsahu přes DACL, nikoli unixové bity. Produkční binárky zůstaly nezměněny. [Reprodukovatelná oprava výhradně testovacího zdroje NTFS](windows-ntfs-test-only.patch). Úplná interaktivní instalace Windows přes prohlížeč, SmartScreen a Shell nebyla ověřena.
- [Společné regrese](regression-tests.json): 48 kontrol řadiče, 13 kontrol žurnálu, 1 historický test plného disku přeskočen. [Rozvržení](layout-qualification.json).

**Limity:** všechny instalační a migrační zkoušky používaly izolované testovací peněženky bez skutečných prostředků. Soukromá PQ a společné odesílání z obou typů zůstatku dosud nejsou dokončené. macOS a iOS nemají veřejné balíčky. Historické stabilní GitHub vydání 1.0.27 není automaticky přepsáno.

EN: All six CATH Wallet 1.0.40 packages are publicly available on the official LAJKTO update channel. Android in-place installation and all four Linux isolated upgrades passed. Windows offline RPC preservation, layout, 48 controller checks including actual NTFS DACLs and Defender scan passed; complete interactive Windows installation is not qualified.

DE: Alle sechs CATH-Wallet-Pakete 1.0.40 sind im offiziellen LAJKTO-Updatekanal veröffentlicht. Android-Installation und alle vier isolierten Linux-Updates bestanden. Windows-Offlinedaten, GUI-Layout, 48 Controller-Prüfungen einschließlich NTFS-DACLs und Defender geprüft; vollständige interaktive Windows-Installation nicht geprüft.
