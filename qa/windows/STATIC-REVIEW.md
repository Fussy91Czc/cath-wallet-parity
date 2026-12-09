# Windows normal GUI QA: independent static review

Review date: 2026-12-09 (Europe/Prague).

**Verdict:** the reviewed design is suitable for an isolated functional QA trial after the new candidate identity and provenance are verified and consistently pinned. This is a static design review, not a Windows runtime PASS, antivirus clearance or publication authorization. No encrypted handoff or Windows GUI execution was performed as part of this review.

## Reviewed code snapshot

| File | SHA-256 at review |
|---|---|
| `.github/workflows/cath-windows-normal-133.yml` | `0576e9346ac38105a231fc55999239348834aeaddd365ce2455ec006b07088e7` |
| `qa/windows/private_candidate.py` | `23cfee9ccc245c9bac143e602e40dd45ee4ab76a5792ef57540a7f0a929ab35d` |
| `qa/windows/normal_upgrade.py` | `51e28ffb72b32a5d5cc8be41324c21372f4d55ff3b6d3f7afe2ca2cc0c240e25` |

`PRIVATE-TRANSFER.md` was also read and updated with the pending-rebuild boundary and the corrected RPC ownership description. Candidate pins in this snapshot still describe the historical private ZIP; they must not be used as evidence about the new build. Subsequent pin/provenance edits need a consistency review before dispatch.

## Resolved findings

- The workflow now contains one job with `contents: read`, no release/draft mutation, no explicit API token and checkout credentials disabled. A read-only native desktop/Defender preflight precedes key generation and the public-key artifact, and does not create the QA directory.
- The candidate's Internet-origin marker is retained and verified through ZIP extraction. Both GUI versions start through `ShellExecuteExW` with the normal `open` verb. No zone bypass flag, security-dialog override or protection change is present.
- The RPC port must be owned by a `cath-wallet-rpc.exe` descendant of the active GUI PID. Its environment is checked, and the same PID plus creation-time identity must terminate after that GUI closes. A stale old-version RPC cannot satisfy the new GUI's native-session assertion.
- pywinauto action logging is explicitly disabled before password entry. GUI failure reports include fixed `QAError` messages or an exception type, without dependency exception text. The TLS server cleanup distinguishes a created server from a started server.

## Safeguards found in the reviewed code

The encrypted recipient metadata binds repository, workflow commit, run ID, attempt, source reference, package size/hash and recipient-key fingerprint. RSA-OAEP/SHA-256 and AES-256-GCM authenticate the canonical header. The sender separately requires an independently verified public-key fingerprint; the receiver matches its Actions execution and verifies the exact decrypted bytes. Exclusive file creation and artifact `overwrite: false` avoid replacing an existing delivery. The receiver deletes its private key after successful decryption.

The GUI helper requires the expected disposable hosted Windows environment, the exact run-and-attempt directory, an interactive desktop and no pre-existing CATH process/profile/settings. It filters credential-related environment names before launching native children and verifies the actual GUI and owned RPC environments without logging values. This is an inheritance safeguard, not a claim that same-user native code is a full credential sandbox.

The functional assertions cover real .31 GUI unlock and visible address, its actual update check and platform selection, the real download control, an exact browser-origin ZIP download, portable program-file replacement, and real .33 GUI unlock with the same visible address, authenticated native contact, zero balance, key bytes/file identity and installed version. Three named window-only PNGs are taken after corresponding UI assertions. Missing controls, blocked startup/download, security prompts that prevent completion and partial runs do not become PASS.

Defender state is recorded before and after the run and must remain unchanged. The code neither disables it nor changes exclusions, restores quarantine or clicks security overrides. A hosted image's existing disabled state would still not establish antivirus clearance.

## Conditions still open

1. Complete the authorized rebuild from the published immutable .33 GUI source and the exact public .31 native runtime. Record its own source/build provenance, ZIP SHA-256 and byte size. Update both helpers, workflow source reference and handoff together before generating keys or transferring ciphertext. Version/filename equality does not imply equality with the historical private candidate or inherit any earlier QA result.
2. Verify the selected Actions run/head commit and public artifact before sealing. The operator's independent identity check remains a required trust boundary.
3. Execute the reviewed candidate in the disposable Windows runner. Read its final exit status and sanitized receipt and independently inspect all three real wallet-window PNGs. Static review alone leaves the Windows runtime gate open.

The HTTPS feed is a local fixture with temporary trust/hosts setup; production feed/certificate delivery is not tested. Portable program-file replacement is performed by the helper after browser download; this is not an app-managed installer. Hard cancellation can prevent normal cleanup, so disposable-VM teardown remains necessary. The review does not authorize public release or a production-feed change.

## Addendum: rebuilt candidate pin consistency

On 2026-12-09 a read-only comparison confirmed that both Python helpers changed only the candidate byte-size and SHA-256 constants relative to the code snapshot above. Replacing those two new values with the old values in memory reproduces the exact previously reviewed file hashes. The workflow hash is unchanged.

| File | Updated SHA-256 |
|---|---|
| `qa/windows/private_candidate.py` | `22b9205e506a8fa08954420bffd39eae8ef3421562c5507f6c02562a1ab5b404` |
| `qa/windows/normal_upgrade.py` | `f8ca8a16cdc4d6a945fa8af7b732f9c8ab9641199bb118a5dc7c5ee8c4aff9e6` |

The two helpers, sanitized handoff and `PUBLIC-BUILD.json` consistently identify the new ZIP as **119607585 bytes**, SHA-256 **`89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40`**. The build record identifies GUI SHA-256 `a2835a3a39dce7b3608e5934807a29b8d99ea3bda13fa1b4d785e00811cf31dd`, public source commit `73125de579112b732b949075f512d4de8e80f4fe`, source manifest SHA-256 `1c062b807bc502a95e6828a2625e763399ec376e433c226727616b717ad1fe47` covering 615 files, and the same public .31 native runtime. Its recorded changed package path is only `CATH-Wallet/cath-wallet.exe`.

This addendum verifies consistency of the reviewed local code and recorded metadata. Independent examination of the actual rebuilt ZIP remains the source/artifact reviewer's responsibility before sealing. The receiving-run identity still requires independent confirmation. The updated handoff correctly records `normal_gui_test: pending`; no normal GUI or publication result is established by this pin check, and none is inherited from the earlier candidate.
