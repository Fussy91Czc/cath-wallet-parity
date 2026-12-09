# CATH Wallet 1.0.33 – Ubuntu 22.04 amd64 only

Official updater: https://lajkto.eu/cath/mainnet/

The balance overview separates standard and post-quantum funds. Unknown means unverified, not zero. This update does not enable spending from both balances in one transaction or private PQ migration. No consensus changes.

## Verified scope
- Ubuntu 22.04.5 LTS, glibc 2.35, X11 software-rendered startup.
- Exact 1.0.31 to 1.0.33 DEB upgrade with unchanged synthetic wallet address, key-file bytes and contact; actual wallet GUI unlock and new overview.
- Existing wallet updater selected the exact Ubuntu package even when a higher AppImage version was present; isolated HTTPS test verified download bytes and installation via the normal menu launcher.
- Official live updater checked in Czech, English and German; public artifact SHA-256 verified.
- No real funds, live PQ balance, or physical audio-device tests. No production wallet data touched.

Other platforms remain on earlier releases. Debian 13 1.0.33 is excluded pending security review. This GitHub release mirrors the official verified Ubuntu binary without replacing the common stable release. The public source QA branch covers the overview; it is not a complete production PQ implementation.

Upgrade the existing installation; retain wallet data and backup.

## CZ
Oprava přehledu pro Ubuntu 22.04. Běžné a PQ prostředky jsou oddělené; neověřený stav není nula. Aktualizuj stávající instalaci, nemaž data ani zálohu. Společná platba a soukromá PQ migrace nejsou součástí tohoto vydání.

## DE
Übersichtskorrektur für Ubuntu 22.04. Reguläre und PQ-Mittel werden getrennt angezeigt; ungeprüft bedeutet nicht null. Bestehende Installation aktualisieren, Daten und Sicherung behalten. Gemeinsame Zahlungen und private PQ-Migration sind nicht Bestandteil dieses Updates.

SHA-256: `75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325`
