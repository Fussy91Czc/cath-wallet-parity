# Linux Wallet 1.0.31 → 1.0.33 verification

This records the released Ubuntu 22.04 DEB, Debian 11 Legacy archive and Linux
AppImage. It distinguishes package selection, installation, wallet preservation
and GUI review. It does not qualify every historical launcher or an untested
platform.

## Published artifacts

| Package | Bytes | SHA-256 |
| --- | ---: | --- |
| `CATH-Wallet-1.0.33-Ubuntu22.04-amd64.deb` | 59,823,256 | `75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325` |
| `CATH-Wallet-1.0.33-Linux-Legacy-Debian11-x86_64.tar.gz` | 89,472,366 | `bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52` |
| `CATH-Wallet-1.0.33-Linux-x86_64.AppImage` | 79,788,536 | `901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c` |

[GitHub Linux release](https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/cath-wallet-linux-v1.0.33)
and the [official checksum file](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.33-Linux-SHA256SUMS.txt)
identify the same immutable files. The publication workflow verified complete
downloads, lengths and digests before mirroring them. Its successful run is
[48253964035](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48253964035).
The Linux release is a prerelease; the cross-platform stable `latest` tag was
deliberately left on `cath-wallet-v1.0.27`.

## Actual old-wallet update selection

The actual 1.0.31 application was run in isolated Ubuntu 22.04.5 or Debian 11
environments with synthetic wallet data. A private HTTPS release fixture used
the normal official hostname inside the isolated network namespace. Its CA
was trusted only within that disposable environment. It was never installed
into a user's browser or host trust store.

The old GUI selected the exact 1.0.33 package for its channel. Competing higher
versions for another Linux channel did not displace it: the Ubuntu and Legacy
cases included a higher AppImage version; the AppImage case included a higher
Ubuntu DEB version.

The desktop-browser hook recorded the URL passed by the actual application.
The QA helper then fetched that URL from the private HTTPS fixture and checked
the full package digest. This is not a claim that a real desktop browser
automatically installed the update. The desktop updater delegates a download
link to the operating system; installation or portable replacement remains a
user action.

## Installation and existing data

- Ubuntu: the existing 1.0.31 DEB was upgraded with `dpkg`; the installed version
  became `1.0.33-1`, and the new desktop-menu launch was checked.
- Legacy: the verified archive was extracted into a new portable directory and
  the 1.0.33 application used the existing synthetic wallet data.
- AppImage: the actual old and new AppImages were run with
  `--appimage-extract-and-run`. **FUSE mounting was not tested.**

Each preservation test used a new, empty wallet created by the old native RPC.
The new package reopened the same key file and retained its digest and file
identity, address and synthetic contact. Balances were zero. There was no
external network access from these isolated upgrade runs.

The native RPC was unchanged in these three package lines, with SHA-256
`4ae474c5413f5025836d3e97a870adaca0ffdf2321984a06b339799b76ff39e5`.
Payload comparisons found only the GUI executable changed. This does not
classify the separately built Debian 13 RPC; see the
[Debian 13 security hold](Debian13-security-hold.md).

## GUI follow-up review

The original automatic receipts deliberately left visual-review fields pending.
A subsequent visual inspection on 9 December 2026 confirmed that the captured
1.0.33 overview shows an open wallet, the “Close book” control, separate ordinary
and post-quantum balances, and explicit unknown/unverified labels. An unavailable
mainnet height in this isolated test was not displayed as a verified zero balance.

Reviewed overview screenshot SHA-256:

```text
c3e5cfca9286784a8dd18b1f9eb993926ef86446bc983e5e10faa6f7da6ac21a
```

The original receipts remain unmodified. Screenshot review is a separate piece
of evidence from the native key/address/contact assertions. Neither the empty
wallet tests nor that image establish real funded PQ migration, private PQ
transfers or payments combining both balance sources.

## Limits relevant to older installations

The actual runtime upgrade evidence is for **1.0.31 → 1.0.33**. The unchanged
source parser was also compared with stable 1.0.27, but an earlier Ubuntu 1.0.27
package investigation found a stale desktop wrapper. A source comparison cannot
prove which binary every older shortcut launches. If an old Ubuntu installation
offers AppImage, the explicit Ubuntu DEB on the official page is the documented
fallback. Retain the existing wallet data and backup when replacing the program.

These packages do not provide a silent desktop installer, combine ordinary and
PQ funds in one payment, or add private PQ migration. Other platform release
gates are tracked separately.
