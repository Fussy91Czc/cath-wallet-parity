# Linux 1.0.34 — final package and AppImage digest evidence

This directory retains the original packaging receipts/logs, the corrected final package receipt, independent final archive inventories, the first stopped metadata review, and the exact C sources used to check the AppImage legacy digest. No wallet files, secrets, installable packages or compiled helpers are included.

## Evidence map

| Record | Purpose |
| --- | --- |
| [package-receipt.json](package-receipt.json) | Final package identities after correcting the AppImage's reserved digest field |
| [source-package-receipt.json](source-package-receipt.json) | Exact retained original packaging receipt; same bytes as `original-packaging/package-receipt.json` |
| [original packaging](original-packaging/package-receipt.json) | Original packaging stages, matching logs, and before/after inventories |
| [final serialized verification](serialized-pass/verification.json) | PASS: directly inspected final DEB, Legacy archive and AppImage filesystem; links to six complete inventories |
| [initial metadata review](initial-digest-review/verification.json) | Original failed receipt; associated job metadata and complete captured stdout/stderr are retained alongside it |
| [upstream C verification](upstream-c-digest-verification.json) | PASS: separately compiled upstream C implementation reproduces both original and corrected embedded digests |
| [reference source pins](upstream-reference/SOURCE-PINS.json) | Exact upstream source commit, URLs, file hashes, local adapter hashes and independently checked ELF field offsets |

The original digest review stopped because the copied prefix contained populated digest metadata. It did not establish that the public `.33` checksum was invalid. Subsequent analysis of the exact upstream algorithm verified the original checksum and identified that copying it into the new `.34` image left a stale value. The final correction changed only the reserved 16-byte digest field; the original candidate remains preserved separately.

The final receipt explicitly inherits the original packaging evidence rather than relabeling its stages as rerun. The independent final verification then reads the actual corrected archives. Both Ubuntu22 and Legacy files remain byte-identical to their original candidates. AppImage payload data, executable runtime code, signatures and update-information bytes remain unchanged by the digest correction.

## Result identities

- Final package receipt SHA-256: `1dd111a6aaebd771c97154852485e36f85719a821e744e70bec07b5796c90b92`.
- Original package receipt SHA-256: `a71a59b2f7f79a7472b650e944ea41624f04fbd75525087738020f34bf3ae58b`.
- Final serialized-verification receipt SHA-256: `5eb4e15f397787469565f9bacf3b8fe6dd2283f2fc0214266bab2edddabc9559`.
- Corrected AppImage SHA-256: `8146ceca6f49e95199c2aa3e1ec95eae43b39ed166b877b6ef1e562e69e424fa`.
- Original `.33` embedded MD5: `5c8b640af7bc694d134a019245e4d098`; corrected `.34` embedded MD5: `68e7d78b52d901d8f2306ed93a0ef8c5`.

MD5 here is legacy AppImage metadata, not the release integrity algorithm. The package pins and downloads use SHA-256. The upstream legacy routine has specific chunk-buffer behavior and is not interchangeable with ordinary whole-file MD5 after zeroing reserved sections.

## Reproduce the independent C check

Use the exact original and corrected AppImage files identified in `upstream-c-digest-verification.json`. Verify their SHA-256 values first. From `upstream-reference`, create a fresh disposable build directory and compile the retained sources:

```bash
mkdir digest-qa
TMPDIR="$PWD/digest-qa" cc -O2 -Wall digest.c md5.c probe.c -o digest-qa/digest-probe
digest-qa/digest-probe /path/to/CATH-Wallet-1.0.33-Linux-x86_64.AppImage
digest-qa/digest-probe /path/to/CATH-Wallet-1.0.34-Linux-x86_64.AppImage
```

The helper reads the files as data and prints the two expected MD5 values above. It never executes either AppImage. `probe.c` supplies the exact ELF section offsets independently parsed from these pinned files; it is deliberately not a generic calculator for arbitrary AppImages. `digest.c`, `md5.c` and `md5.h` are unchanged upstream sources. The upstream MIT license and the MD5 implementation's public-domain notice are retained. The successful compiler was GCC 14.2.0 with `-O2 -Wall`; the prior preparation failure and dedicated temporary-directory correction are disclosed in the reference receipt.

To repeat the full static package comparison, use [verify_packages_134.py](../../../qa/linux/verify_packages_134.py) and the [documented finalization procedure](../../../qa/linux/AppImage-digest-finalization.md). Actual old-wallet update and wallet-data preservation are separate runtime evidence.

## Traceability

- Initial stopped review: SentinelX job `job_c12242a3d5f0`, exit 1, 2026-12-09 12:41:37–12:41:43 UTC; original job metadata and log retained.
- Correction and full static verification: SentinelX job `job_44b5717882e4`, exit 0, 2026-12-09 12:47:47–12:48:05 UTC.
- Independent upstream C check: SentinelX result `script_job_abe2dfe9d8c34165b503d7cb99eb8833`; observation at 2026-12-09 12:50:03.869576 UTC.
- Text-only export archive: 1,029,156 bytes, SHA-256 `935c28c4b34caef6532a3561d17fcbaac398884a966e32d1ce9405fdf913481a`; its hash was checked before local extraction. The export archive itself is an intermediate transfer file and is not included in this repository.

Original stage logs retain their diagnostic build paths to preserve their recorded hashes. No production wallet, password, RPC credential or private key was accessed by this workstream.
