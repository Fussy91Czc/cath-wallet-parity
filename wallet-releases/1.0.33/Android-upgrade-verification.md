# Android 1.0.33 upgrade verification

**The exact public 1.0.32 APK was upgraded in place to the publisher-signed 1.0.33 candidate. Package replacement and direct native wallet-data checks passed; the actual opened GUI was visually observed. The complete automation exited 1 because an additional authenticated GUI-RPC probe remained inconclusive with HTTP 401. This is not an all-green automated test run.**

## Artifact identity

| Field | Verified value |
| --- | --- |
| Candidate | `CATH-Wallet-Android-arm64-1.0.33.apk` |
| Candidate size | 47,038,641 bytes |
| Candidate SHA-256 | `05bd63e792655ce497ce4d0acfdabf158aa1d1bf65652f1271f600e3ad636486` |
| Package | `eu.lajkto.cathwallet` |
| Upgrade | `1.0.32` / versionCode `132` → `1.0.33` / versionCode `133` |
| Public 1.0.32 SHA-256 | `7fc3ba22dc129672aa8806216fa966992ddf3da855d1e16ee0acdc319a7b50e2` |
| Shared publisher certificate SHA-256 | `d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb` |
| Verified signatures | APK signature schemes v2 and v3 |
| Alignment check | `zipalign -c -P 16 4` passed |

Every non-signature ZIP entry matches the unsigned candidate, SHA-256 `963ad72b7dada3397d0f74f874e510deab6fc64927926d91c69aa671046e6f8a`. The existing protected publisher identity was used locally; no key or password appears in these records. Neither APK was re-signed with a test certificate for this final upgrade test.

## Results

| Check | Result |
| --- | --- |
| Android `adb install -r --no-streaming` | **pass** |
| Original `firstInstallTime`, app UID and private data directory | **pass — unchanged** |
| Encrypted wallet key bytes and inode before first opening with .33 | **pass — unchanged** |
| Direct native RPC opening with original synthetic password | **pass** |
| Same native address, saved synthetic contact and zero funds | **pass** |
| Candidate cold launch and foreground activity | **pass — first launch, no second relaunch required** |
| Actual GUI unlock | **visual_pass** — password controls were replaced by the opened overview, wallet actions, and the first-unlock protection dialog |
| Additional probe of the GUI-owned authenticated RPC session | **inconclusive — HTTP 401**, including the separate `get_version` diagnosis |
| Full automation process | **exit 1** — its final assertion depended on that additional probe |

The probe supports both Basic and Digest and disables proxies. The server advertised Digest; the final probe recorded 40 HTTP 401 responses. Its authentication failure was not resolved, and it cannot establish that the visibly opened wallet remained locked. The original receipts were retained unchanged, including their failed probe flag and exit status.

## Visual evidence and rendering limit

The Android workstream inspected the final exact signed candidate image `actual-upgraded-ui.png`, SHA-256 `362e4a899597ca052f471bdac2452a04224795f49560274e965dd6e6ec545e48` (94,337 bytes, 390 × 844). The release coordinator also independently inspected this exact final image, the earlier identical-payload QA image, and the .32 renderer comparison image. This follow-up review changes neither the original automation exit status nor its failed probe flag.

The same diagonal brown rendering artifacts also appear with the exact public .32 APK in the same SwiftShader emulator. Its comparison image SHA-256 is `4518e59f3c78b8e4527383254c2b9e6d4bc4ef178ea41e30f6b3782becb18f98`. PNG chunk CRCs and the displayed-media hashes agree; the artifacts are not caused by image transfer. This is a shared emulator rendering limitation, not evidence that .33 introduced a regression. Clean physical-device rendering and every balance label were not independently verified on Android.

## Scope and limitations

- The dedicated API 35 x86_64 emulator ran the ARM64 application. IPv4/IPv6 egress was blocked before installation, Wi-Fi was disabled, and only a synthetic zero-funds wallet was used. No signing/relay RPC, real payment or migration occurred.
- **The installation was driven by ADB.** The old wallet's online download and Android system installer launched from its own update button were **not exercised end to end**. This report must not be presented as that stronger test. The package ID, certificate continuity and increasing versionCode support the tested package replacement path.
- The opened wallet required no restore, seed entry, export/import, or replacement wallet. The test does not cover every historical Android version or private/combined-balance PQ payments.
- The QA package and owned emulator were cleaned up. Dedicated ADB/emulator ports 5106, 5606 and 5607 were confirmed closed afterward.
- This workstream prepared a private signed candidate and evidence. It did not publish the APK or change production.

The machine-readable record is `android-runtime-qa.json`; artifact metadata is [Android-artifact.json](Android-artifact.json).

## Release qualification decision

The observed package replacement, direct native data preservation and independently viewed actual GUI unlock qualify this candidate for a **preview with the stated limits**. This is not a claim that the full automation passed, that the old in-app download/installer flow was exercised, or that a stable physical-device release is qualified. The auxiliary RPC authentication issue remains open. Production publication is recorded separately from these original test observations.
