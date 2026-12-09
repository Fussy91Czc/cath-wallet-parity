# CATH Wallet Windows 1.0.31 → 1.0.33 verification

Verified on 9 December 2026 using native Windows 10 build 19045. These checks cover the actual packaged executables. They do **not** establish completion of a normal-mode GUI upgrade, interactive unlock, or old-wallet updater download/install flow.

## Verified package provenance

| Item | SHA-256 |
|---|---|
| Public Windows 1.0.31 ZIP baseline | `bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c` |
| Windows 1.0.33 candidate ZIP | `9d275eeec1a980d0c876152a2e355d3652e92be574b2360be9d70957bb52e6bb` |
| Wallet RPC, identical in both packages | `aff701de6878c6197d124e51abb7bba518f0df778242ef77f5516165a5fd1321` |
| Windows 1.0.33 GUI executable | `b9b6085b88cd3a0ced13471ece9de4b7a67020268eb8f986079163d06a7d0a85` |

Both ZIPs were hashed and their complete extracted payload manifests compared. Only `CATH-Wallet/cath-wallet.exe` differs. The baseline was locally named with a QA suffix; its digest matches the public [1.0.31 desktop checksum file](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.31-Desktop-SHA256SUMS.txt) retrieved over HTTPS during verification.

## Native offline wallet-data upgrade — PASS

The 1.0.31 package RPC created a new synthetic zero-balance wallet and one synthetic address-book entry. The 1.0.33 package RPC then opened the same files using the same temporary password. Checks confirmed:

- Identical key-file SHA-256 and Windows file identity before and after the upgrade check.
- Identical public address and address-book contact.
- Zero balance before and after.
- Successful authenticated RPC startup and clean wallet close.

Both RPC processes used explicit dedicated wallet directories, `--offline`, `--non-interactive`, a loopback listener, and an unavailable daemon endpoint on a loopback port reserved by the test. Authentication stayed enabled. Passwords and RPC credentials were generated at runtime and were not printed or written into the receipt. No signing, transfer, relay, refresh, or migration method was allowed by the harness. Real wallet files were not selected.

Two preliminary harness failures were resolved without changing either product binary: Python's ordinary file open did not support the native login file's delete-on-close sharing mode; the harness was corrected to use the same Win32 share flags as `nativewallet.cpp`. Python urllib's digest implementation returned HTTP 401; authenticated requests with the already-installed `requests` library and Windows curl succeeded. The final data-preservation test passed using requests digest authentication.

## Exact packaged GUI smoke — PASS with stated limits

Both package executables passed their built-in `--layout-test 1100 --capture <prefix>` check with exit code 0 on native Windows. The test exercised cover opening, page navigation, payment-control presence, settings version/update controls, protection dialog, advertising controls, and local-node layout.

The GUI ran with Qt's **offscreen platform plugin and software rendering**, using Qt 6.11.2. This was an actual QML/application execution; it was not an interactive Windows-desktop test.

A read-only Qt path probe confirmed that the built-in layout mode changes the organization/application to `CATH-Wallet-QA` / `CATH Layout`, uses `qttest/CATH-Wallet-QA/CATH Layout` for data, and uses a separate HKCU settings key. The QA data directory did not exist before or after either run. The QA settings contained only an existing language preference, which remained unchanged. Mining/node startup is omitted by the built-in layout mode; update checks, advertising, and peer sharing were disabled in the QA settings.

The GUI test was **not network-isolated**. Its built-in navigation can request the public confessional room catalogue. It did not join a room, send a chat, start wallet RPC, submit wallet data, sign, or relay a payment. Host firewall, proxy, Windows features, accounts, and antivirus settings were unchanged.

Screenshots were produced with recorded digests. Independent visual review was not completed: the media-reading connector rejected the source directory as outside its configured read paths. No relocation or alternative read was used to bypass that restriction.

## Remaining release gate

Normal-mode GUI opening/unlocking of the synthetic 1.0.31 wallet, the actual old updater's platform selection/download action, and complete replacement/relaunch must still be verified in an isolated Windows profile or disposable Windows runner. The existing `--layout-test` self-test does not unlock a wallet and exits automatically; it cannot establish that workflow. Environment variables alone are insufficient to isolate normal Windows Qt settings and known-folder paths.

Do not label the Windows 1.0.33 candidate as fully upgrade-qualified on the strength of these narrower checks. No Windows release was published by this workstream.

## Execution evidence

- Offline data-preservation success: SentinelX job `job_ebe930899814`, exit 0.
- Exact GUI smoke success: SentinelX job `job_c3f86cd3c8a4`, exit 0.
- Receipts: `rpc-upgrade-receipt.json` and `layout-smoke-receipt.json`.
- Final native RPC harness: `rpc_upgrade_verified.py`; GUI harness: `layout_smoke.py`; path probe: `path_probe.cpp`.

The companion JSON is sanitized; it contains no wallet password, seed, private key, real address, or RPC credential.
