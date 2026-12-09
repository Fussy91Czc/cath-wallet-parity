# CATH Wallet 1.0.33 — Windows x64 preview

**DRAFT — normal GUI qualification is PENDING. Do not publish this text or promote the Windows download feed yet.**

This is the newly rebuilt Windows candidate from published GUI source commit `73125de579112b732b949075f512d4de8e80f4fe` and the exact public Windows 1.0.31 native runtime. Only `CATH-Wallet/cath-wallet.exe` differs from the baseline package. It is a different artifact from the earlier private 1.0.33 candidate; historical QA is preserved separately and does not qualify this ZIP.

| Asset | Bytes | SHA-256 |
|---|---:|---|
| `CATH-Wallet-1.0.33-Windows-x64.zip` | 119607585 | `89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40` |

The release also carries the separate `CATH-Wallet-1.0.33-Windows-SHA256SUMS.txt` and `CATH-Wallet-LICENSE.txt`. Existing runtime/dependency notices remain inside the ZIP. GitHub latest stable remains `cath-wallet-v1.0.27`; this release uses `prerelease: true` and `make_latest: false`.

## Changes and update procedure

The overview separates ordinary and post-quantum balances and labels an unverified state. Combined payments from both balances and private PQ migration are not enabled by this release.

The Windows updater opens the official download in the browser. After downloading, close the existing wallet, replace only the portable program files and reopen the wallet. Preserve its data directory and existing backup. This is not an app-managed installer.

## Qualification to complete before publication

The latest isolated preflight was blocked by a visually confirmed Microsoft Defender SmartScreen reputation warning while starting the exact unsigned public .31 baseline. The generic installed-OS GUI control passed. This is not a malware verdict, and it does not qualify or diagnose the new .33 GUI. No security warning was accepted, no new Windows ZIP was published and no feed promotion occurred. [Original JSON/PNG, independent root visual review and conditions to resume](qa/windows/results/48284744084-1/README.md).

PENDING: insert the actual completed Actions run/attempt and evidence links. Record the original final exit status, successful normal-mode .31 updater/browser flow and .33 unlock, the preserved synthetic address/contact/zero balance/key bytes, and independent review of all three actual wallet-window PNGs. Do not infer this result from build tests, `--version`, layout/offscreen smoke tests or the historical private candidate.

The workflow uses an empty synthetic wallet in a disposable Windows runner. Its updater feed is a local TLS fixture; the production feed/certificate is outside that GUI test. Defender's initial state must remain unchanged, Internet-origin markers are preserved, and security warnings are not bypassed. A functional QA result is not antivirus or SmartScreen clearance.

Android 1.0.33 and the Debian 13 security hold retain their existing status. The GitHub mirror workflow changes no website feed. A separate, hash-guarded page deployment may make this Windows download visible to the old updater only after successful normal GUI qualification and release review.
