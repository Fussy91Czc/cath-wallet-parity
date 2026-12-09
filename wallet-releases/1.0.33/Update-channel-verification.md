# Older-wallet update channel verification

Reviewed on 9 December 2026 for `Fussy91Czc/cath-wallet-parity`.

## Result

The Debian 13 hold candidate passes the exact shipping C++ release parser. All ten Debian 13 binary `href` attributes are removed from the update feed, including historical links. The other existing hyperlinks remain in the same order and have identical values. The added links point to the review notice and its evidence.

The before and candidate pages were checked as raw source and rendered separately in Czech, English and German. Rendering used a private `native-peer.php` stub returning a synthetic height of zero; no production native query was made. Every rendered page was below 26 KiB, within the updater's 256 KiB page limit.

| Channel | Before hold | Hold candidate |
| --- | --- | --- |
| Android ARM64 | 1.0.32 | 1.0.32 |
| Windows x64 | 1.0.31 | 1.0.31 |
| Ubuntu 22.04 DEB | 1.0.33 | 1.0.33 |
| Linux AppImage | 1.0.33 | 1.0.33 |
| Debian 11 Legacy | 1.0.33 | 1.0.33 |
| Debian 13 DEB | 1.0.31 | No release selected |
| Unsupported | No release selected | No release selected |

As a regression check, removing only the 1.0.31 Debian 13 link selected the historical 1.0.27 package. That demonstrates why every Debian 13 binary link must be withheld during this review. A disclaimer beside an active binary link does not change the legacy parser's selection.

Candidate PHP SHA-256:

```text
658264b4dc02dc31296096ff25179246c7300feaafb60686aca9cc3ae62da85a
```

## Parser and source identity

The checker includes `walletrelease.h` directly from the public repository. It does not duplicate its matching or version-ordering implementation. The existing `test_walletrelease.cpp` also passed its six-channel, numeric-version-ordering, foreign-origin, invalid-suffix, `data-href`, and unsupported-channel checks. Both executables were compiled with GCC 14.2.0, Qt 6.8.2 and `-Wall -Wextra -Werror`.

The parser and `walletupdates.cpp` are byte-identical across the public repository, the inspected stable 1.0.27 source archive, and the retained reviewed 1.0.31 source checkout. The latter declares CMake version 1.0.31; these two files also match its pre-existing source-hash receipt.

| Input | SHA-256 |
| --- | --- |
| `walletrelease.h` | `07d0656da3a3d287a0439b986ea35fdcd1f44de58239e6d77af4817261420984` |
| `walletupdates.cpp` | `4ba3386bf0e8dc0cea77c3c495c19410f4cc86dfa9449ceadddfa62f60629766` |
| Public 1.0.27 source ZIP, 4,828,687 bytes | `d1beeb0f4235c7132fdb0168ba6c296bb52fc646bab28dfb1296d86b6dcd7cbf` |

The source ZIP was read completely over HTTPS and matched the retained archive inspected for these source files. This is source-level compatibility evidence; it does not establish a reproducible mapping to every distributed binary.

Source references:

- [Parser at the reviewed repository commit](https://github.com/Fussy91Czc/cath-wallet-parity/blob/77245c4ca7213a9384f22dce89c256a499def4d4/wallet/android/walletrelease.h)
- [Updater at the reviewed repository commit](https://github.com/Fussy91Czc/cath-wallet-parity/blob/77245c4ca7213a9384f22dce89c256a499def4d4/wallet/android/walletupdates.cpp)
- [Existing channel tests](https://github.com/Fussy91Czc/cath-wallet-parity/blob/77245c4ca7213a9384f22dce89c256a499def4d4/wallet/android/tests/test_walletrelease.cpp)
- [Stable 1.0.27 source archive](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-source.zip)

## What this establishes for an older installation

An installation executing these source versions will select the table's package for its own channel. The updater offers an update only when that selected version is newer than the running application's version. With Debian 13 withheld, the existing updater has no release to select; its current UI reports that the release could not be verified. The website notice supplies the specific reason.

Desktop `openDownload()` delegates the verified official link to the operating system. The user completes DEB installation or portable-package replacement. This does not claim a silent desktop in-app installer. Android has a separate signature-verified download and system installation path; this parser check does not exercise that installer.

Platform selection depends on the running executable and platform build. A retained earlier package investigation found that Ubuntu 1.0.27's desktop menu wrapper could launch an older `/usr/bin` executable while its canonical `/opt/cath-wallet/bin/cath-wallet` reported 1.0.27. Therefore the source-parser match must not be generalized into a claim that every historical Ubuntu launcher selects the DEB. The existing explicit Ubuntu DEB fallback remains appropriate. The separate prior runtime evidence for the actual 1.0.31 updater is the basis for the narrower 1.0.31 upgrade claim.

No wallet GUI, real wallet, payment, miner, native RPC or AppImage runtime was executed in this review. Prior AppImage upgrade evidence uses extract-and-run; it does not establish FUSE compatibility. Candidate selection and preservation of data are separate gates.

## Reuse the checker

From a repository checkout with Qt 6 Core development files and a C++17 compiler, compile `cath-check-release-channels.cpp` with the repository's `wallet/android` include directory and the `Qt6Core` flags returned by `pkg-config`. The checker reads only a local HTML snapshot and writes JSON. It never fetches a network resource or changes a wallet.

From the repository root:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -fPIC -Iwallet/android \
  scripts/cath-check-release-channels.cpp $(pkg-config --cflags --libs Qt6Core) \
  -o /tmp/cath-check-release-channels
```

Then use a separately captured local HTML snapshot:

```sh
/tmp/cath-check-release-channels page.html Android=1.0.32 Windows=1.0.31 Ubuntu22=1.0.33 Debian11=1.0.33 AppImage=1.0.33 Debian13=none Unsupported=none
```

An assertion failure exits with status 1. Invalid arguments, unreadable input or a page above the shipping updater's 256 KiB limit exit with status 2. Change expected versions when reviewing a later release. Preserve the snapshot hash and the resulting JSON so the check can be tied to the exact page reviewed.

`Update-channel-evidence.json` records this review's exact inputs and parser selections. No production page backup or wallet data is included in this deliverable.
