# CATH Wallet 1.0.26 / Native 1.2.0

Final production release for Android ARM64, Windows x64, Debian 13, Ubuntu 22.04, AppImage and Debian 11 Legacy. Both LAJKTO production validators have public PQ consensus rules enabled from height 4657. Genesis and staking at height 10000 are unchanged. Keep your wallet backup and original data directory. Upgrade the full local node to 1.2.0 before using PQ transactions. Wallet balances are protected only after confirmed migration. Public PQ exposes amounts; private PQ remains research. During release coordination the gateway can hold new PQ transfers. Older nodes require an update. Android in-place installation and startup were tested on an isolated Android 15 emulator, not a physical device. Ubuntu packaging was tested inside the Debian 11 compatibility environment. See the attached trilingual release notes for exact build/test scope.

Official downloads: https://lajkto.eu/cath/

## 2026-12-07 — Important PQ activation repair (not yet released)

[Patch PQ-2026-12-07-01 / Wallet 1.0.27](PQ-PATCH-1.0.27.md). Implementation committed; all 34 Linux regression suites and 109 isolated migration/shield checks passed. Android startup verification is incomplete. Public release remains 1.0.26 on all six platforms until the new package checks pass.
