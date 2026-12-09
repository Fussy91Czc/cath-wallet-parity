# Linux 1.0.33 → 1.0.34 actual upgrade qualification

All three final candidates passed the isolated scripted upgrade and subsequent
direct review of original GUI screenshots on 2026-12-09. The exact raw runtime
receipts retain `visual_review: pending`; the separate
`visual-review-release-audit.json` files record the completed image review and
bind it to each original receipt and package hash. `index.json` binds the
qualifying runs, the harness, and the preserved preparatory failures.

## Qualified packages

| Channel | Environment | Package bytes | SHA-256 |
| --- | --- | ---: | --- |
| Ubuntu 22.04 DEB | Ubuntu 22.04 / glibc 2.35 | 59840464 | `a63d01f76170197a5a8dbee913086a85d94bf9edfbc8fb161b8ec7aadab3922a` |
| Debian 11 Legacy tar.gz | Debian 11 / glibc 2.31 | 88222071 | `51df7be16e78887746b43f8118a21f9fc507a866245dd616e920098cf0db5040` |
| Linux AppImage | Ubuntu 22.04 / glibc 2.35, extract-and-run | 87955960 | `8146ceca6f49e95199c2aa3e1ec95eae43b39ed166b877b6ef1e562e69e424fa` |

The GUI source is the exact 615-file `wallet/android` tree from commit
`0216ee347155699b2cfe88f0766c66857ae84d78`. The final AppImage uses the corrected
checksum metadata; the earlier candidate with SHA-256 beginning `2dfebfbd` is
not qualified by these successful runs.

## What actually ran

Each channel started in a fresh overlay with separate user, mount, process and
network namespaces. The lower operating-system root and package inputs were
read-only. The sole network interface was loopback. Home/data/config/cache,
process files, temporary files, display, hosts mapping and fixture certificate
trust were isolated from the host.

1. The exact public 1.0.33 package was installed or extracted. Its unchanged
   native RPC created a new empty synthetic wallet with a random password and
   one synthetic self-contact. The encrypted key hash and inode were recorded.
2. The normal old GUI opened. Its actual updater read a fixture HTTPS page and
   was then manually asked to check again. The page also offered version 1.0.99
   for a different package channel. The actual GUI selected exactly the
   intended 1.0.34 download URL, recorded at the browser boundary.
3. A helper downloaded that URL from the loopback fixture over verified TLS,
   checked the complete byte count and SHA-256, and performed the user's normal
   installation or portable replacement step. Ubuntu used `dpkg`; Legacy used
   the downloaded archive; AppImage used the downloaded executable in
   extract-and-run mode. The helper is explicitly separate from the desktop
   wallet's external-browser action.
4. The installed GUI hash matched the reviewed final build. The new package's
   native RPC opened the same synthetic wallet with the original password and
   verified the unchanged address, contact, zero balance, encrypted key bytes
   and inode.
5. The normal 1.0.34 launcher started. GUI actions opened the existing-wallet
   password form and entered the original password. Original screenshots show
   the transition to the unlocked Overview. The encrypted key bytes and inode
   still matched afterward.

The preparatory native RPC uses login-disabled HTTP only on loopback inside the
private network namespace. Its method allowlist covers creation, opening,
address/contact/balance inspection, storage and closing; it contains no transfer
or relay methods. Passwords are generated in memory and are not written to the
evidence. Synthetic wallet files, private CA keys and server keys are not
included in this directory.

## Evidence and interpretation

Each channel directory contains the original `receipt.json`, `execution.json`,
`case.json`, process and HTTP logs, the exact browser-requested URL, and all six
unmodified 1180 × 780 PNG captures. The screenshot lengths and SHA-256 hashes
match their original runtime receipt; execution-log hashes match their execution
receipts. No raw receipt was rewritten to convert a pending visual review into
a pass.

The direct image review covers `update-offer.png`, `new-locked.png` and
`new-unlocked.png`. The old GUI visibly offers 1.0.34. The new GUI shows the
existing-wallet password form before the unlocked Overview. Its offline values
remain explicitly unverified, including the statement that unverified PQ funds
do not mean zero; protection, backup and network height are also unverified or
unavailable. The identical screenshot hashes across channels are expected:
their screen size, Czech UI and empty offline view are identical, while each
run created a different synthetic wallet, as shown by its distinct key and
address hashes.

This qualifies the controlled upgrade path and preservation of the specified
synthetic wallet data. It does not qualify a real browser, AppImage FUSE mounts,
physical desktop/GPU rendering, audio devices, live blockchain connectivity,
funded migration, or a user's wallet. Native audio warnings are retained in the
GUI logs because the disposable environment provides no PulseAudio service.
The test performed no publication.

## Preserved preparatory failures

Three initial dispatches did not start a runtime: the dispatcher interpreted a
quoted executable token literally and rejected it. The invocation was corrected
to the already permitted unquoted `python3`; no host policy, approval setting or
service was changed. The raw dispatch results are retained in
`preparatory/dispatch-rejections.json`.

Five actual preparatory runs are retained in `preparatory/`:

- The first Ubuntu, Debian 11 and AppImage attempts used updater button
  coordinates from the older 1.0.31 test. Original 1.0.33 screenshots established
  the 47-pixel layout difference. Those runs stopped before downloading or
  installing a 1.0.34 candidate. The original AppImage candidate was also placed
  on hold for its separate checksum-metadata issue; it was not run as 1.0.34.
- The next Ubuntu and Debian 11 attempts reached the correct browser URL, then
  the Python 3.13 HTTPS helper rejected the fixture CA because it lacked the
  required key-usage extension. Those runs also stopped before installation.
  The fixture certificate was corrected with proper critical CA/server
  extensions and a strict hostname/purpose verification preflight. Certificate
  verification remained enabled.

Every failed runtime directory includes the original failure, execution, case,
trace and HTTP logs plus its original update-offer image. An image inventory
records the other captures retained in its isolated host directory. None of
these failures is counted as a passing qualification. The successful final
runs used newly created directories and freshly generated synthetic wallets.
