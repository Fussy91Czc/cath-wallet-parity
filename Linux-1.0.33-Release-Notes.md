# CATH Wallet 1.0.33 – Linux x86_64

Official in-wallet update source: https://lajkto.eu/cath/mainnet/

The overview distinguishes standard and post-quantum funds. An unverified balance is not zero. Combined-source payments and private PQ migration are not introduced. No consensus or genesis changes.

## Verified release scope

- Ubuntu 22.04 DEB: actual dpkg upgrade, X11 startup and unlock, exact platform selection in the old wallet, verified download.
- Debian 11 Legacy: glibc 2.31, actual old 1.0.31 updater selected the exact tar.gz, verified HTTPS download and unpacked 1.0.33 launch and unlock.
- AppImage: Ubuntu 22.04.5, actual old 1.0.31 updater selected the exact AppImage despite a higher Ubuntu DEB version in the isolated feed; verified download and actual AppImage extract-and-run launch and unlock. FUSE mounting was not tested.
- All three preserved an isolated synthetic zero-fund wallet and contact. No live funded wallets, physical audio devices or live PQ balances were tested. Desktop updater opens the official package download; the user completes the OS installation or portable replacement.
- Production HTTPS artifacts verified against SHA-256; official feed checked for CZ, EN and DE. Android remains 1.0.32; Windows and Debian 13 remain 1.0.31. Debian 13 candidate is withheld pending the security review.

Keep wallet data and backup; do not uninstall or recreate your wallet merely because the overview separates balance categories.

## CZ

Oprava přehledu pro Ubuntu 22.04, Debian 11 Legacy a AppImage. Aktualizaci nabídne stávající peněženka 1.0.31 v nastavení. Zachovejte data a zálohu. AppImage bylo ověřeno bez FUSE. Nejde o aktivaci soukromé PQ migrace ani společné platby.

## DE

Übersichtskorrektur für Ubuntu 22.04, Debian 11 Legacy und AppImage. Die bestehende Wallet 1.0.31 bietet das passende Update in den Einstellungen an. Daten und Sicherung behalten. AppImage wurde ohne FUSE geprüft. Keine Einführung privater PQ-Migration oder gemeinsamer Zahlungen.

## SHA-256

```
75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325  CATH-Wallet-1.0.33-Ubuntu22.04-amd64.deb
bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52  CATH-Wallet-1.0.33-Linux-Legacy-Debian11-x86_64.tar.gz
901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c  CATH-Wallet-1.0.33-Linux-x86_64.AppImage
```

This partial release mirrors the official Linux binaries; it does not replace the common stable release. Public source branch is an overview QA snapshot, not a complete production PQ implementation.
