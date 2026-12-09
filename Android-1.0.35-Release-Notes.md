# CATH Wallet 1.0.35 — Android ARM64

9 December 2026 · application `eu.lajkto.cathwallet` · version code **135**

## What this update fixes

A wallet with confirmed earlier PQ migration batches could still demand the existing backup again after reopening and disable **Continue with another batch**. This update can authenticate the existing PQ owner using the original native wallet's stored spend signature, bound to the same wallet, network, PQ owner, original budget and first transaction. The first migration still requires backup verification. If the stored signature cannot be verified, the existing-backup verification remains available.

Every new batch retains its own amount/fee limits, preview and explicit approval. History checks do not modify the migration journal. Immediately before saving a newly approved batch, the wallet rechecks synchronization, active payments, staking and the pinned chain state. Background balance refresh waits for those operations to finish.

The overview now displays **Total in wallet**, calculated with exact atomic-unit arithmetic from confirmed ordinary and PQ holdings. A fresh native synchronization, strict confirmed native balance and matching block hash are required. Pending transfers between ordinary and PQ funds cannot be counted twice. The sum includes locked confirmed funds; the existing amount available to send is shown separately.

During verification, the previous PQ amount is labelled **last verified / updating**. A grey shield during that period does not claim that funds disappeared. A verified zero PQ balance is distinguished from an unknown balance. The combined total does not introduce a payment that spends both types of funds together.

All new messages are translated into Czech, English and German.

## Installation and verification

Install over the existing Android application, keeping its data and existing backups. In **Settings → Check for updates**, download the verified update and confirm installation in Android. The APK uses the same original publisher certificate as 1.0.34.

Exact build and upgrade receipts are retained in `wallet-releases/1.0.35/`. The upgrade qualification uses a disposable, unfunded Android emulator wallet; it does not transfer a user's funds or qualify a particular physical phone. Migration and coherent-balance scenarios are covered by controller tests, while a separate offline native-engine test verifies the real signed-consent persistence and authentication contract.

The unchanged journal disk-full test is recorded as skipped because it requires a dedicated constrained filesystem. The original and updated emulator rendering limitations are recorded with the upgrade evidence.

## Exact identities

- Source commit: `92f862ff266f7f64adf64ef01789e1788aa99c95`
- APK: `CATH-Wallet-Android-arm64-1.0.35.apk`
- APK SHA-256: `0ab0b45e18bf3f1f00691d79b20c745f6589e0a0cc192c64522337836cf96d07`
- Publisher certificate SHA-256: `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`

This Android update retains the four native engine/node/OpenSSL payloads from the verified 1.0.34 APK. It does not replace the blockchain, genesis, wallet keys or staking activation schedule. GitHub publication is an Android preview and does not change the existing stable release or desktop update channels.
