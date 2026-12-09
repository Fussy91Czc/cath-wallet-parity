# CATH Wallet 1.0.34 — Android ARM64 preview

**Android ARM64 preview with a verified signed update from the original public 1.0.33.**

## What this update fixes

After a previous public PQ migration batch was confirmed, stopped, paused or had used its original limits, version 1.0.33 could say another batch needed separate approval while providing no way to prepare it.

Version 1.0.34 adds **Continue with another batch** / **Pokračovat další dávkou** / **Mit einer weiteren Übertragung fortfahren**. This action checks the previous transfers and opens a fresh preparation. Enter the new input and fee limits, review the prepared amount and fee, then approve that single new transaction. Preparation, status checks and cancellation do not send a transfer.

Existing migration history and its original approved limits are retained. Historical transactions cannot be reactivated by a new approval, and unused allowance from a new approval does not authorize an additional transaction.

## Update from the installed Android wallet

When this preview is offered in version 1.0.33, open Settings and choose Check for updates. Download the verified update and confirm the Android system installer. Install the update over the existing application.

The package remains `eu.lajkto.cathwallet`, with version name `1.0.34`, version code `134`, and the same original publisher certificate:

`d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`

In the migration panel, choose **Pokračovat další dávkou**, prepare one batch, review it and confirm its separate approval. An existing backup proof, the correct synchronized local node and the current chain policy remain prerequisites.

## Exact source and package

| Item | Exact identity |
|---|---|
| Signed APK | CATH-Wallet-Android-arm64-1.0.34.apk |
| Size | 47,046,833 bytes |
| APK SHA-256 | 699250269893bf25606a45391c4c8bd2c100d323812d2f5bc9b511f3d9cc7f92 |
| Source commit | 4c930d6a35eb34d0a681c42f3db854b29d6d8de3 |
| Source inventory | 615 files; SHA-256 cfca973ad0537ab614d3b49b83ca6f0c28f98fcc83e4321a5d87417221e4b012 |
| Build receipt SHA-256 | eb600e97e0b21ebf3eca7d2db82b92d35ffdaadc3cd37fe0bff324ee0351e601 |
| Regression receipt SHA-256 | a69866edee0f1dadce6300a2ef753edba41a67ca4a2c9199cd62de4930db6a13 |

The Android package metadata identifies version 1.0.34 / code 134, ARM64, minimum SDK 26 and target SDK 34. APK v2 and v3 signatures verified against the same publisher certificate as the original public 1.0.33. The four bundled native node, wallet-RPC, crypto and SSL payloads remain byte-identical to that baseline. All 199 packaged entries remained unchanged during signing, and the 615-file source inventory remained unchanged after signing.

The exact source is [commit 4c930d6](https://github.com/Fussy91Czc/cath-wallet-parity/commit/4c930d6a35eb34d0a681c42f3db854b29d6d8de3). The release retains the original [build receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/android-build.json), [source inventory](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/source-134-manifest.json) and [raw evidence index](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/evidence-index.json).

## Verification scope

The new source passed all four required regression suites with actual exit code 0:

| Suite | Coverage |
|---|---|
| pq-dormant-ui-three-languages | Migration interface and generated translations in CS, EN and DE |
| pq-migration-journal | Existing journal history and separately approved new batches |
| public_migration_mock_qt | Real migration-controller transitions with synthetic RPC responses |
| public_migration_existing_journal | Continuation from existing migration journals |

See the original [regression aggregate](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/regression-tests.json), [UI receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/ui-regression.json) and [backend receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/backend-regression.json). The raw earlier configure, wrapper, packaging and signing failures remain retained with their actual status. A failed earlier attempt does not substitute for a passing new stage.

The original public 1.0.33 discovered the new release using its own update button, downloaded it through Android DownloadManager, and verified the original publisher certificate. The normal Android system installer updated the application to 1.0.34 / code 134. Downloaded, cached and installed APK bytes match the SHA-256 above. The encrypted wallet keys, address, synthetic contact, application UID, data directory and first-install timestamp were preserved. The same synthetic password opened the wallet through the native wallet and the actual application interface. The completed controller returned exit 0 and the disposable fixture was cleaned up.

The parent reviewer independently viewed all four original PNGs. See the [complete upgrade evidence and images](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/Android-direct-update-verification.md) and [reviewed receipt](https://github.com/Fussy91Czc/cath-wallet-parity/blob/cath-wallet-android-v1.0.34-preview/wallet-releases/1.0.34/android-direct-update-qa.json). The emulator exhibited SwiftShader diagonal rendering artifacts already in the unmodified 1.0.33 baseline. The screenshots verify the observed update/unlock states; this is not a clean physical-phone rendering qualification. Earlier harness preparation and incomplete attempts remain separately recorded with their real outcomes.

Controller and journal regressions use synthetic data. Android update qualification uses a disposable zero-funds wallet and a controlled HTTPS feed. This does not claim a funded mainnet migration or a physical-device test.

## Journal compatibility

Existing v1 migration journals are read without conversion during startup, confirmation checks, new preparation or cancellation. The first separately approved new batch is atomically recorded in v2 with the previous history and budgets intact. Older applications do not understand new v2 approvals; downgrading an updated journal is not supported.

The update does not create replacement wallet keys, reset the wallet, change genesis or modify consensus or the staking activation at block 10000. Private PQ migration and combined ordinary/PQ payments are outside this fix.

## Distribution

This is an Android preview. The shared latest stable release remains `cath-wallet-v1.0.27`. Windows remains on its current 1.0.31 channel, Linux packages on 1.0.33 and Debian 13 on its documented security hold. GitHub mirroring and the later production updater-page promotion are separately verified steps.
