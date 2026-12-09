# Windows 1.0.33: independent source and package review

**Result: PASS for public-source provenance and package integrity, 9 December 2026.**
This review covers the new Windows candidate built from the immutable public
source snapshot. It does not claim reproducibility of an earlier GUI binary,
normal GUI operation, or successful end-to-end updater qualification.

## Exact inputs and output

The reviewed public source is commit
[`73125de579112b732b949075f512d4de8e80f4fe`](https://github.com/Fussy91Czc/cath-wallet-parity/commit/73125de579112b732b949075f512d4de8e80f4fe).
Its complete `wallet/android` Git tree has **615 files, 9,364,655 bytes**.
Every path, Git blob, mode and size matches the public
[source manifest](https://github.com/Fussy91Czc/cath-wallet-parity/blob/73125de579112b732b949075f512d4de8e80f4fe/wallet-releases/1.0.33/source/source-manifest.json).
The peer independently rehashed all 615 extracted build inputs, before and after
the build: no changed, missing or additional source file was found.

The existing runtime came from the public
[Windows 1.0.31 release](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-desktop-v1.0.31-preview).
The release API independently confirms the baseline ZIP's size and digest.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| Public source manifest | 192,200 | `1c062b807bc502a95e6828a2625e763399ec376e433c226727616b717ad1fe47` |
| Public Windows 1.0.31 ZIP | 123,369,653 | `bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c` |
| New Windows 1.0.33 ZIP | 119,607,585 | `89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40` |
| Preserved native wallet RPC | 24,747,486 | `aff701de6878c6197d124e51abb7bba518f0df778242ef77f5516165a5fd1321` |

The new GUI SHA-256 is
`a2835a3a39dce7b3608e5934807a29b8d99ea3bda13fa1b4d785e00811cf31dd`.
It matches the compiled executable, the assembled package tree and the final ZIP
entry. The new build used public source and public runtime inputs; it did not
copy the restricted earlier .33 candidate.

## Production settings and package preservation

The peer checked the actual final CMake cache and the generated Ninja build file:

- Mainnet candidate and production release flags are **ON**.
- The linked public PQ activation height is **4657**.
- The unchanged public schedule fixes staking at **10000**.
- Migration, staking and backup LAB flags are **OFF**.
- Experimental chain snapshots are **OFF**; the build type is Release.

Both ZIPs contain the same ordered set of **1,756 entries**. Exactly one entry
changes: `CATH-Wallet/cath-wallet.exe`. All **1,755 remaining entries** are byte
identical, including the native RPC, runtime libraries, assets and **178 license
or notice files**. Their individual hashes are included in the machine-readable
peer receipt. Native executables were not rebuilt.

The new x64 GUI has the same set of direct PE DLL imports as the public .31 GUI.
There are no added direct imports. This static comparison supports runtime
preservation; it does not replace the separate normal-GUI and update test.

## Build evidence reviewed

The build receipt records GCC **16.2.0**, Qt **6.11.2**, CMake **4.4.3**, Ninja
**1.13.2**, and OpenSSL **3.6.4**. Compiler/tool hashes are retained in the peer
receipt as recorded build metadata; the peer did not rebuild the application.

Configuration and build exited **0**. The final targeted CTest log records all
five suites passing in **3.71 seconds**:

- `pq-migration-journal`
- `pq-migration-scan`
- `pq-profile-policy`
- `pq-profile-signatures`
- `wallet-release-channels`

Earlier helper attempts encountered a Windows environment-key casing issue and
a CMake compiler-path backslash escaping issue. The build operator corrected
the helper, retained failed-configuration evidence and completed the same
unchanged public source inputs. Those preparation failures are not presented as
successful application tests.

## Evidence and limits

[windows-public-build-peer.json](windows-public-build-peer.json) contains the
independently computed source/package checks and all preserved license hashes.
[public-reference-verification.json](public-reference-verification.json) records
the independently retrieved public commit/tree, manifest identity and baseline
GitHub release asset digest.

This peer performed only reads, hashing and static inspection. It did not start
another build, run the wallet, read a real wallet, modify GitHub or production, or
qualify an older binary as reproducible. The build operator's separate
`--version` check is a loader/version check; the normal GUI and updater remain a
separate qualification gate.
