# CATH Wallet 1.0.38: desktop parity and public catalog audit
Date: 10 December 2026

## Scope and evidence
The operator reported that Android 1.0.38 passed a real-device acceptance check. That is a user report, separate from the archived Android 15 emulator test receipt. No new Android APK was built or altered in this audit.

All six published packages are still version 1.0.38: Android ARM64, Windows x64, Ubuntu 22.04 DEB, Debian 13 DEB, Debian 11 Legacy TAR.GZ and Linux x86_64 AppImage. The exact qualified package SHA-256 values remain in [STATUS.md](STATUS.md), [Android manifest](android-preview-manifest.json), [Windows manifest](windows-preview-manifest.json) and [Linux manifest](linux-preview-manifest.json).

The desktop builds use the same reviewed GUI source revision `828306a7cc193355b2cfb600d783cfec934a98b9` and the corresponding native whole-plan migration RPC. Their shared Qt/QML modules include `WalletBalanceOverview.qml`, `PostQuantumMigration.qml`, `PostQuantumProtection.qml`, `PostQuantumPayment.qml`, `SettingsPage.qml` and `Main.qml`. The built GUI uses production PQ height 4657; the blockchain, genesis, staking schedule, wallet data and user keys were not changed.

## Additional desktop checks

| Platform and test | Result | Qualification |
|---|---|---|
| Windows x64 packaged `cath-wallet.exe` | 3/3 layout starts at 390, 900 and 1100 px | Windows 10, Qt offscreen software backend, isolated APPDATA/LOCALAPPDATA; [raw receipt](windows-layout-parity-20261210.json). |
| Linux reviewed `cath-wallet` executable | 3/3 layout starts at 390, 900 and 1100 px | Qt offscreen software backend, disposable XDG profile; [raw receipt](linux-layout-parity-20261210.json). |
| Original Windows 1.0.38 preview | Qualified with stated limits | [10 component suites, package validation, offline RPC compatibility and Defender scan](windows-qa/windows-138-qualification.json). |
| Original Linux 1.0.38 packages | Qualified with stated limits | [Ubuntu 22.04, Debian 11, AppImage upgrade checks](linux-upgrade-qa/qualification-final.json); [Debian 13 independent qualification](linux-build/debian13-review/qualification.json). |

The added smoke tests verify application startup, UI layout and screenshot generation. The requested language markers in their filenames do **not** by themselves verify actual in-app language selection; the prior QML suite covers CS/EN/DE separately. No funded transaction, wallet migration of real coins or standard interactive desktop upgrade is claimed by these additional tests.

## Website lists and descriptions

A real inconsistency was found and corrected: `/www/cath/index.html`, `/www/cath/en.html` and `/www/cath/de.html` still advertised 1.0.27 as the current six-platform release. All three now advertise six current 1.0.38 preview downloads, link the appropriate three GitHub releases and checksum files, describe whole-plan **public** PQ migration, and explicitly distinguish the archived stable 1.0.27.

The edited pages were served back over public HTTPS with HTTP 200 and byte-for-byte identical content. [Publication receipt](site-publication-20261210.json) records the source, target SHA-256 and rollback location. Repository snapshots matching production are [CZ](../../web/cath/index.html), [EN](../../web/cath/en.html) and [DE](../../web/cath/de.html); [deployment guidance](../../web/cath/README-release-1.0.38.md).

| Public URL | Published SHA-256 |
|---|---|
| https://lajkto.eu/cath/ | `7c56a8c80c9375e9a1d7170fc815891280c14d289bd90e589727b7597797f9fc` |
| https://lajkto.eu/cath/en.html | `1348ffe81f504c52686f1d136a04ad70d1c1056b20d6cded008efff4149082e0` |
| https://lajkto.eu/cath/de.html | `f3aea006d692c228b95d5b62818eb3b47885b427f969cc2cfe8d6c5202eaf330` |

The official update page `https://lajkto.eu/cath/mainnet/` already selected 1.0.38 for all six channels in CS/EN/DE; this was verified using the production shipping parser. The GitHub README and [release STATUS](STATUS.md) also list all six 1.0.38 packages. The three dedicated GitHub prereleases remain published. Shared GitHub stable `cath-wallet-v1.0.27` is intentionally unchanged.

## Differences not silently called parity

- **Update installation:** Android offers signed in-app download/install. Windows and Linux currently check the official feed but open the package download in a browser and require a manual install or replacement. `WalletUpdates::inAppInstallSupported()` returns false on desktop.
- **Windows distribution:** The ZIP is not Authenticode-signed. An ordinary browser / Mark-of-the-Web / SmartScreen / full GUI upgrade was not retested; the additional tests only exercised the existing isolated layout mode.
- **Linux AppImage:** Extract-and-run succeeded in prior qualification; a real FUSE mount was not retested.
- **PQ capabilities on all platforms:** Private PQ migration and combined spending of ordinary and PQ balances remain unfinished, and this work does not claim them complete. The PQ shield identifies verified PQ funds only.
- **Release integrity:** No binary was repackaged or republished under an existing version for a docs-only website correction. All existing 1.0.38 package digests are retained.

Conclusion: the source, native migration route, desktop release artifacts and official six-platform download catalogs are aligned at **1.0.38**, with the above platform-specific verification and installation differences transparently recorded. This is not a claim that every end-to-end hardware workflow is identical to Android.
