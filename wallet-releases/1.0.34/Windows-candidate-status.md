# Windows 1.0.34 — candidate and remaining distribution prerequisite

**9 December 2026: Windows 1.0.34 is built and its eight selected component
suites pass. It remains an unpublished candidate; the Windows update channel
still offers 1.0.31.**

This work continues the Android 1.0.34 migration-batch repair on Windows. The
GUI source is the same public cross-platform implementation; no additional
wallet, protocol, consensus or native-RPC change is introduced.

## Completed build and package checks

| Item | Result |
| --- | --- |
| Candidate | `CATH-Wallet-1.0.34-Windows-x64.zip` |
| Size | 119,615,482 bytes |
| ZIP SHA-256 | `48d159a61a13edafa28fe06e738f7239501247cb9e8a534d377fcabd862edfa9` |
| GUI SHA-256 | `556eb979df919d57e5b45b0a1fb74982e1e382667321fa0436e67d04ae67b350` |
| Native RPC SHA-256 | `aff701de6878c6197d124e51abb7bba518f0df778242ef77f5516165a5fd1321` |
| Packaging | Only `CATH-Wallet/cath-wallet.exe` changed among 1,756 ordered ZIP entries |
| Notices | All 178 license/notice files retained byte for byte |
| Native signatures | GUI is `NotSigned`; no Authenticode identity was added |

Configuration, compilation, tests and the packaged `--version` check all exited
zero. The build used GCC 16.2.0, Qt 6.11.2, CMake 4.4.3, Ninja 1.13.2 and
OpenSSL 3.6.4. The actual CMake cache preserves public PQ activation at **4657**,
staking at **10000**, Release mode, disabled LAB flags and disabled experimental
chain snapshots. The same 615 source inputs matched before and after the build.

All six main component suites passed: migration journal, migration scan,
production profile policy, PQ signatures, update-channel selection, and the
CS/EN/DE migration UI. The two additional suites exercise the real migration
controller with synthetic RPC responses and continuation from existing journal
records. The real controller translation unit is copied byte for byte into
that harness; dependencies are replaced explicitly with test stubs.

An independent read-only review rehashed the complete candidate and baseline,
compared all archive entries and source inputs, and verified the original log
hashes for all seven build steps. Static PE inspection found the same fifteen
direct DLL import names as the public .31 GUI. These are provenance and
component findings; the runtime gate below is still open.

Evidence: [build receipt](windows-build.json),
[independent review](windows-build-review.json),
[PE/signature comparison](windows-static.json),
[main component results](logs/windows-targeted-tests.log), and
[controller/journal results](logs/windows-backend-tests.log).
Published test logs replace the local build path with a placeholder; the review
records both the original and the published log digests.

## Source identity

The build is pinned to public commit
[`0216ee347155699b2cfe88f0766c66857ae84d78`](https://github.com/Fussy91Czc/cath-wallet-parity/commit/0216ee347155699b2cfe88f0766c66857ae84d78).
Its complete `wallet/android` tree contains **615 files, 9,400,062 bytes**.
The existing .34 source manifest originally records commit `4c930d6`; an
independent comparison of all Git paths, modes, blob IDs, sizes and checked-out
SHA-256 values confirms that the manifest exactly matches the selected main
commit. See [the source-reference receipt](windows-source-reference.json).

The candidate builder is [build_134_candidate.py](../../qa/windows/build_134_candidate.py).
It requires the exact pinned source manifest and the exact public Windows .31
ZIP, refuses an existing output/build directory, checks source bytes again after
compilation, verifies the actual CMake production profile, and permits only
`CATH-Wallet/cath-wallet.exe` to differ in the package. Native RPC, runtime
libraries, resources and notices retain their original bytes.

## Qualification boundary

The selected component suites run against temporary synthetic data, including
the real migration controller with synthetic RPC responses. The packaged
`--version` check exits before wallet or settings construction. These checks do
not open the normal wallet, verify a real balance, transfer funds, or qualify
the complete old-updater/browser/replacement/unlock workflow.

The previous exact-public-.31 normal startup attempt remains decisive evidence
of a **SmartScreen unrecognized-app warning**, recorded in
[the original .33 QA startup hold](../../qa/windows/results/48284744084-1/README.md).
That warning concerns distribution reputation; it is not itself a malware
verdict. No unchanged normal-startup retries or security overrides were used
for this continuation.

On 9 December 2026 a [read-only query](windows-publisher-precondition.json) of the build workstation's Windows
`CurrentUser/My` and `LocalMachine/My` stores found no code-signing certificate.
No key was exported, no account was changed, and no security setting was
modified. There is therefore no existing Authenticode identity in those stores
that this continuation can apply. This check does not inventory separate
hardware tokens or external signing services.

**The Windows update channel remains on 1.0.31.** A completed candidate build
does not authorize a claim of complete upgrade qualification. The legitimate
publisher/distribution prerequisite and actual normal GUI upgrade test remain
open; the existing release gate must remain pending until supported by exact
artifact evidence. The separate Debian 13 security hold is unaffected.
