# Linux 1.0.34: verification of the promoted live update feed

**PASS — 9 December 2026, 13:16:54 UTC / 14:16:54 Europe/Prague.**

After the production feed promotion was reported complete, three unauthenticated
HTTPS GETs captured the actual Czech, English and German responses from
`https://lajkto.eu/cath/mainnet/?lang=cs`, `?lang=en` and `?lang=de`. All returned
HTTP 200 without redirects. The unchanged shipping C++ parser selected these
exact versions and paths in every response:

| Shipping channel | Version | Selected path |
| --- | --- | --- |
| Android | 1.0.34 | `/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk` |
| Windows | 1.0.31 | `/cath/downloads/CATH-Wallet-1.0.31-Windows-x64.zip` |
| Ubuntu22 | 1.0.34 | `/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb` |
| Debian11 | 1.0.34 | `/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz` |
| AppImage | 1.0.34 | `/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage` |
| Debian13 | None | Empty |
| Unsupported | None | Empty |

All three checker invocations exited with status 0. The Python controller also
compared the complete seven-channel JSON objects against the expected versions
and exact paths. It does not duplicate the parser's regular expressions or
version-ordering logic.

## Original captured responses

| Original file | Bytes | SHA-256 |
| --- | ---: | --- |
| `cs.html` | 29938 | `a201c0109e108b792f1bb744350a55fc15c42b95bd6ae96c69c9fab981752943` |
| `en.html` | 28842 | `961d842cd6808c6f2b749cc3f36b07b100756b930090848366468c03eae03ce5` |
| `de.html` | 30750 | `ae274fde1db983710240bf6a0d9db27e1e82591c44d602664b767ae56add3479` |

These are the original, unedited response bodies. The `*-http.json` files retain
the response headers, status, exact URL, timing, body hash and checker result.
The original checker stdout and stderr are saved separately. All three live
stdout files have SHA-256
`f1813e44f5e6c07f5ac2515e059d23f4fdf6cf65e4b3691e5baf5087559b7901`;
all stderr files are empty. Each response is below the shipping updater's
262144-byte limit. Identity content encoding, normal TLS certificate validation
and a bounded read were required; redirects, environment proxies and
authenticated requests were not used.

## Exact source and preparation

`walletrelease.h` is byte-identical in the public 1.0.33 tag at commit
`1e224497dd4fb6abb1a717b2859053b63b8a8454` and the qualified 1.0.34 source at
`0216ee347155699b2cfe88f0766c66857ae84d78`. Both files are 1778 bytes, share Git
blob `f33e395ae0d8a810ce3764a8d63c5964c6d49d67`, and have SHA-256
`07d0656da3a3d287a0439b986ea35fdcd1f44de58239e6d77af4817261420984`.

The repository's unchanged `scripts/cath-check-release-channels.cpp` includes
that header directly. Its source SHA-256 is
`d08dffdf7d521db132e3411a929e88f9491167c819b4b6d5243439fad3220602`.
Exact copies of both source files are included here. The checker was freshly
built with GCC 14.2.0, Qt 6.8.2, C++17 and `-Wall -Wextra -Werror -fPIC`; the
resulting helper SHA-256 is
`bef4b7dd0455d4e237272dc98bcddf8d7a5478145bee634b248fb5f48a733710`.
Before any live request, it reproduced all seven recorded channel results on
the three retained HTML responses from the prior Android 1.0.34 promotion.
The preparation receipt and original build/offline-check logs are included.

The separate controller is `qa/linux/verify_live_feed_134.py`, introduced in
commit `329201c80493774ddbbab247b57b4d938ba7a384`. Its SHA-256 is
`4dbbd420b0e4664cbd8541ccd8c55590a1faa8f811daf54ace030f72188b2a4b`.
`shipping-parser.json` is the unchanged final live receipt; `index.json` binds
the exact local evidence files. `execution.json` preserves the successful host
job result, `job_9aaa0c21264a`.

## Scope

This establishes actual public-feed selection using the same parser source
shipped in 1.0.33 and 1.0.34. It is not a claim that every historical application
binary or launcher was executed against the live website. The actual .33 → .34
package/GUI upgrade qualification is recorded separately in `linux-upgrade-qa`.
This verification did not execute a wallet, native RPC, installer or package,
access user funds, or change any production file. It issued exactly three
read-only public GET requests. Debian 13 remained withheld and the Windows
channel remained on 1.0.31.
