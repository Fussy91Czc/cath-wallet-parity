# Android: actual in-app update verification, 1.0.32 → 1.0.33

**Result: passed in a controlled, operator-assisted Android QA environment on 9 December 2026.** The exact public 1.0.32 app found, downloaded, verified, and opened Android’s system installer for the exact publisher-signed 1.0.33 APK. After system confirmation, the installed app retained the original synthetic wallet and opened its GUI with the original password.

This is a new, separate result. The earlier `adb install -r` harness still has exit **1** because its additional authenticated GUI-RPC client received HTTP 401. Neither that history nor its original receipts have been rewritten.

## Exact artifact identity

| Field | Old public app | Installed update |
|---|---|---|
| Package | `eu.lajkto.cathwallet` | `eu.lajkto.cathwallet` |
| Version name / code | 1.0.32 / 132 | 1.0.33 / 133 |
| Bytes | 47,030,449 | 47,038,641 |
| SHA256 | `7fc3ba22dc129672aa8806216fa966992ddf3da855d1e16ee0acdc319a7b50e2` | `05bd63e792655ce497ce4d0acfdabf158aa1d1bf65652f1271f600e3ad636486` |

Both APKs have the original publisher certificate SHA256:

`d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb`

The new APK’s server payload, the old app’s verified cache file, and the final installed `base.apk` all matched the new SHA256. No APK was modified or re-signed for this test.

## Observed update path

1. The public .32 app’s visible **Check for updates** button requested its original `https://lajkto.eu/cath/mainnet/` URL and displayed that 1.0.33 was available.
2. **Download verified update** used Android DownloadManager to retrieve all 47,038,641 bytes from the original versioned HTTPS APK URL.
3. The old app displayed **The verified update is ready** and **Install verified update**. Its verifier checks package identity, requested version, increasing version code, and the pinned publisher certificate. The independent QA checks established SHA256 equality; this report does **not** claim that .32 itself fetched an external SHA256SUMS file.
4. The app opened the normal Android **Install unknown apps** screen. **Allow from this source** was enabled for this disposable CATH app through the UI.
5. Returning to the old wallet and pressing its install button opened the system question **Do you want to update this app?** Pressing **Update** produced **App installed.**
6. PackageManager reported 1.0.33 / 133 and `installer=com.google.android.packageinstaller`. **The .33 upgrade was not performed with adb install-r.** ADB installation was used only to set up the initial .32 app.

## Preservation and actual GUI

The UID, private directory, and first-install timestamp stayed unchanged. Before first opening the updated native wallet, the encrypted key’s bytes/hash, inode, owner, and size were unchanged. The native engine opened it with its original synthetic password and returned the same address, synthetic self-contact, and zero balance.

The actual .33 GUI then cold-launched and accepted the same original password. The backup onboarding appeared; **Not now** dismissed it. The final image shows an unlocked **Overview**, the .33 balance disclosure, and wallet controls. The app remained the foreground activity. No additional authenticated GUI-RPC experiment was run.

## Controlled network and scope

The test used a dedicated API 35 `google_apis/x86_64` userdebug AVD running the ARM64 APK with SwiftShader. Only a synthetic zero-funds wallet was present. A copy of the already offline QA image was booted, and guest egress rules were installed before enabling its virtual Wi-Fi.

A disposable QA CA was added to the guest’s temporary system/Conscrypt trust-store mounts. Guest `hosts` mapped the original hostname to loopback; an ADB reverse route reached a TLS server bound only to host loopback. Standard TLS verification and the app’s publisher pin remained enabled. The controlled server returned only the test feed, exact APK, and checksum endpoint; other paths returned 404.

The IPv4 OUTPUT guard accepted loopback and local DHCP broadcast, then dropped everything else. IPv6 outside loopback was dropped. Captive-portal checks were disabled only inside this QA guest. This permitted DownloadManager to see a connected network without permitting the wallet to contact public services. **No production feed was changed by this test.**

## Execution details and limits

The final controller exited **0**, but this was an **operator-assisted test**, not a claim that every helper invocation passed unattended:

- The first bootstrap timed out in `adb remount` before app installation. It was cleaned up; one concrete retry used temporary guest namespace binds.
- The input helper initially assumed the Qt password field would expose `password=true`; this app reported `password=false`. Two attempts stopped before typing. The original ephemeral synthetic credential was recovered only from the single owned QA driver process and entered into the reviewed field without printing it or writing a memory dump. A subsequent Windows encoding error occurred after input while decoding the keyboard diagnostic; a bounded keyboard-state check completed the action. The actual original-password GUI unlock then passed. No credential literal occurs in the evidence text files.
- Diagonal SwiftShader artifacts are shared by exact .32 and .33. The reviewed screenshot is useful evidence of the opened GUI, but it does not establish clean physical-device rendering.
- Public network access was deliberately blocked. The displayed checking/unverified balance states do not establish synchronized live balances.
- This runtime test covers **.32 → .33**, not every historical Android version or OEM installer.

The new AVD and loopback TLS server were stopped, all owned ports were verified closed, the disposable AVD was removed, and the temporary TLS private keys were deleted. No production wallet, device, signing secret, or other emulator was touched.

## Older public baseline: static 1.0.27 check

The exact public [1.0.27 Android APK](https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-1.0.27.apk) was downloaded separately for static inspection. Its 56,316,081 bytes and SHA256 `32e9d8e9a0a530120ccfb73a91ce693991b88d7e0c7decebb37b04e1e5ece430` match the published repository manifest. `apksigner verify` exited 0; `aapt2` reports the same package, version name 1.0.27 and version code 127. Its publisher certificate is identical to .32 and .33, and the codes increase 127 → 132 → 133.

This establishes package/signature/version compatibility for the older stable baseline. **No runtime .27 → .33 upgrade was tested.** The individual .27 SHA256SUMS URL returned 404, so the exact downloaded bytes were checked against the public `wallet-releases/current.json` manifest; the manifest snapshot hash is recorded in [android-127-static-compatibility.json](android-127-static-compatibility.json).

## Evidence

The machine-readable record is [android-direct-update-qa.json](android-direct-update-qa.json), including exact screenshot hashes, protocol details, exit statuses, and cleanup evidence.

Most useful images, all 390 × 844 with valid PNG CRCs:

| Evidence | SHA256 |
|---|---|
| [Old app verified update ready](android-direct-update/old32-verified-update-ready.png) | `efdec2a8f6ca46a0d3ae1b00750603b67ba35ba619a060f30cfa665291f8b70e` |
| [System update confirmation](android-direct-update/system-update-confirmation.png) | `44fc1ee9aa96985e70c128726116eee0133312df2ad8e3e97b8d9fb381612477` |
| [System installation completed](android-direct-update/system-update-result.png) | `9fa62d22c904960c1c4627783251e9a08c4e432a7f9320d92f4040c6d2d6b64f` |
| [New app unlocked Overview](android-direct-update/new33-unlocked-overview.png) | `a2aef8736a0d6b0eb76244ab796aca57d7b999d93d7d18f8353e63167f0aaacb` |

Agent `/root/android_upgrade` visually inspected the old update screen, system confirmation/success, and final unlocked Overview. The release coordinator independently reviewed the verified-update-ready screen, system confirmation and success, and the final unlocked Overview. The final image confirms the opened Overview, actual checking/unverified labels, inactive/unverified protection, and known SwiftShader artifacts. The four linked images were transferred and their local SHA256 values rechecked against the originals. Retained raw evidence is on the QA host in `fussai-direct-update-3_y6x_2i`; temporary private TLS material is removed.


## Relationship to publication

The controlled HTTPS test did not change the production feed. Live publication and feed selection are recorded separately in [Android-publication.json](Android-publication.json). After this test, the live default feed was promoted to Android **1.0.33**. The exact shipping parser selected .33 from each CS/EN/DE response; Windows stayed .31, Linux .33, and Debian 13 remained withheld. The [deployment receipt](Android-feed-promotion.json) records the final page SHA256 `0865ea2e6f72c7797c9e461b377e3e78a3a1bc434f70d3c0e10dbbbb2b8e9b80` and preserves the first automatic rollback after an immediate HTTP check served the prior cached page. The original [ADB-based report](Android-upgrade-verification.md) and [runtime receipt](android-runtime-qa.json) retain their exit 1 / HTTP 401 history.
