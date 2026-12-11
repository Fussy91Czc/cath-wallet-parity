# CATH 1.0.39: published website snapshots and deployment guard

The three static Apache landing pages here match the real production HTML after the 11 December 2026 Android migration-recovery update. They are **not** an Android download, and they must not be used to overwrite the PHP updater. The production Apache DocumentRoot is `/www`, with main site paths:

| Repository | Production | SHA-256 |
|---|---|---|
| `web/cath/index.html` | `/www/cath/index.html` | `c0219a3e42e4963c78e842889ea9146e6834fa22d0a17e5ce08e9b6c7f16dcbb` |
| `web/cath/en.html` | `/www/cath/en.html` | `f98c6689b63119d2b2eb497e206ccf03f7030ab617af8637bc916c3ce46467b0` |
| `web/cath/de.html` | `/www/cath/de.html` | `c8b86effb5437517dcd43c5db303f0279bf71dbd863072a80f2177f61a43637c` |

These pages correctly distinguish **Android 1.0.39** (signed recovery update) from **Windows, Ubuntu 22.04, Debian 13, Linux AppImage and Debian 11 1.0.38**, and retain stable 1.0.27 as a historical archive. The live updater `/www/cath/mainnet/index.php` now supplies the Android 1.0.39 official HTTPS link in CZ/EN/DE; its existing desktop 1.0.38 entries are unchanged. Only the exact signed Android APK was updated; desktop binaries were not republished.

The publication receipt `wallet-releases/1.0.39/site-publication-verified.json` confirms all three HTTP 200 responses with exact served hashes. Backups of previous HTML snapshots remain on the host. When making future deployments, verify existing live hashes and make an atomic per-file replacement with rollback; never replace the whole Apache root or alter wallet data, blockchain, pool or daemon processes. The canonical signed APK is still `https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.39.apk` (SHA-256 `58f3d3948771ca95b57ee9cfb26daafa8c5f5e4dcc31e1d96de117ccc5b1bb9e`).

**Not claimed:** a separate GitHub 1.0.39 binary prerelease. The GitHub source fix, release notes, QA and website snapshots are published; binary availability is currently via LAJKTO. This record never asserts that the user's real wallet has finished migrating its remaining ordinary balance.
