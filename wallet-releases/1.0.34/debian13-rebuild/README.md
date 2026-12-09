# Debian 13 — fresh native RPC rebuild

**Result: the two separate source/build directories produced identical RPC
bytes.** Both outputs are 18,569,864 bytes with SHA-256
`ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba`.
The [final completion receipt](completion.json) records the successful
comparison, unchanged toolchain and unchanged retained source. This is a build
result, not a security clearance or a published release.

This work replaces the unavailable Microsoft-submission path with a fresh,
recorded build and an independent source review. It does not declare the old
Defender alert a false positive, and a successful build alone does not clear a
security hold. Security scans and runtime qualification are separate evidence.

## Source and unchanged network profile

The retained source commit is `8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03`, tree
`132f2f49a5b7c2256827cba7ca98519b46fa48c9`. The fresh builds use that commit
without source changes. The selected profile is the original mainnet, public
PQ activation at block **4657**, and staking activation at block **10000**.
Founder-candidate, development-network and every rehearsal/lab flag remain off.
These values are checked in both the CMake cache and the actual compiler
commands before compilation begins.

The old executable is never run by this work. The native output keeps its
historical filename `cath-wallet-rpc-regtest`; the filename does not select the
network. The compile-time profile above does.

## Publicly available reproduction input

Download [CATH-Native-1.2.0-source.zip](https://lajkto.eu/cath/downloads/CATH-Native-1.2.0-source.zip).
The exact file is **10,890,196 bytes**, SHA-256
`d74fa92f937cce4743b476356c5c7527027616b83f18b3e8dd5d1c681fe3680b`.
The recipe checks both values before extracting any file, rejects unsafe ZIP
paths and symlinks, and uses new source/build directories for each run.

All 2,257 archived files match the retained tracked sources byte for byte.
The full Git tree contains 2,665 files: the archive omits 402 test files and
six RandomX ancillary/audit files. The omissions are listed in the public-input
verification receipt. Tests are disabled in this release build, and all 293
source files enumerated by the configured compiler database are present in the
public archive. The archive was freshly extracted and configured successfully;
the two full builds in this work use fresh Git clones of the verified commit.

The ZIP omits `.git`. The public-archive recipe therefore explicitly supplies
the exact generated `build/version.cpp` observed from the verified commit,
with native version tag `8a1c278a2`. This generated metadata file has SHA-256
`045c0945f1ee527a4d7977725bfb875bc90365ae4a0fb071e02c75d7bb94f4e8`.
No distributed source file is modified. This step prevents an unrelated parent
repository or an `unknown` Git tag from changing the resulting binary.

On Debian 13 with the recorded toolchain/dependency versions installed, run
from this repository's root:

```bash
mkdir -p "$PWD/debian13-reproduction"
python3 qa/linux/rebuild_debian13_rpc.py \
  --public-source-zip /path/to/CATH-Native-1.2.0-source.zip \
  --parent "$PWD/debian13-reproduction" \
  --jobs 4
```

This does not require access to a private source checkout. The script does not
install or update packages. `toolchain-before.json` records installed Debian
package versions and hashes of the actual compiler/build tools; use those
versions when comparing against this build's exact output hash. A later
toolchain may produce different bytes even from the same source.

## Reproducibility and boundaries

Each run gets a separate source clone/extraction, build directory and temporary
directory. No previous object files or ccache are used.
`SOURCE_DATE_EPOCH` is pinned to the source commit time `1796582407`; compiler
file/debug paths are mapped to fixed `/usr/src/cath-native` locations. These
normalizations remove build-directory/time variation and do not change the
network profile or wallet functionality. Existing compiler hardening remains
enabled, and the final ELF is inspected as data for RELRO, immediate binding,
non-executable stack and absent RPATH/RUNPATH.

The runs are on the same recorded Debian 13 host. Equality of their output
hashes establishes repeatability across the two fresh build directories; it
does not establish independence of two separately provisioned machines.
Installed compiler/dependency files were checked against local dpkg metadata.
That check detects local file drift but is not an independent attestation of
the host or of the package database.

Builds need no network download. The recipe uses a restricted, explicit build
environment, but does not claim network-namespace isolation. It never invokes
either old or newly built wallet RPC, opens wallet data, changes antivirus
settings, restores quarantined files, or changes the live update channel.

The exact recipe actually launched is retained with the evidence. The main
recipe additionally supports the public ZIP input described above; its source
extraction/configuration check is recorded separately from the full Git-based
builds.

The first background invocation reached the execution service's 600-second
limit during the second build. Its original receipt and complete captured
output remain unchanged. The remaining target is continued in the same second
build directory, with the same configured sources and flags; objects from the
first build are not reused. `completion.json` records that continuation and the
final comparison separately from the interrupted invocation.

The recorded original wrapper also set `HOME` to a new directory within each
run. That wrapper is retained unchanged for an accurate record. Review found
that overriding `HOME` conflicts with the workspace execution instructions, so
the future reproduction recipe removes that override. This is a wrapper-only
correction, unrelated to antivirus results; the native sources and compilation
options remain unchanged.

## Evidence map

| Record | Purpose |
| --- | --- |
| [completion.json](completion.json) | Final comparison of both complete native outputs and unchanged source/toolchain checks |
| [rebuild.json](rebuild.json) | Exact initial invocation receipt, retained at interruption; completed first run and second configuration |
| [initial-job-timeout.json](initial-job-timeout.json) | Complete captured first invocation output and the 600-second timeout |
| [completion-job.json](completion-job.json) | Successful continuation job, exit 0 |
| [executed-rebuild-recipe.py](executed-rebuild-recipe.py) | Exact historical wrapper, including the disclosed original HOME override; retained as evidence |
| [resume-after-timeout.py](resume-after-timeout.py) | Exact three-step target continuation and final comparisons |
| [source-files.json](source-files.json) | All 2,665 retained source file identities |
| [retained-input-inventory.json](retained-input-inventory.json) | Historical RPC identity, old cache profile and identical translation header |
| [toolchain-before.json](toolchain-before.json) | Actual installed build tools and Debian package version pins; after snapshot is identical |
| [linked-system-libraries.json](linked-system-libraries.json) | All 20 external system library prerequisites, resolved file hashes and package owners |
| [system-headers.json](system-headers.json) | Hashes of 3,837 system headers observed in the actual Ninja dependency database |
| [public-input-check/verification.json](public-input-check/verification.json) | Public ZIP comparison, exact omission list and successful configuration with all 293 enumerated source files present |

Both CMake caches, compiler command databases, Ninja recipes, configure/build
logs, generated version files and static ELF reports are included beside these
records. The original source cache is also retained. Diagnostic paths in these
original records are preserved so their hashes remain verifiable; no wallets,
private keys, credentials, installable packages or compiled binaries are stored
in this evidence directory.

Final completion-receipt SHA-256:
`201a8007b76c3afdcf86b11f40bb99a2945c07033cd559b0c7792a2c06e7985a`.
The text-only transfer archive was verified before extraction: 529,890 bytes,
SHA-256 `858e3cdc99a4ba1004b00cebbd7b7a9fdaddd51d63ce3e46e9697ee65b11aed9`.
The archive itself is an intermediate transfer file and is not committed.
