# HTTPS and private delivery passed; normal old-wallet launch unresolved

Run [48278289352](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48278289352), attempt 1, workflow commit `ad083c4037850d2d663435a8888ae28d07642717`, job `148213761579`, 9 December 2026.

| Artifact | ID | Bytes | SHA-256 |
|---|---:|---:|---|
| `cath-windows-133-preflight-48278289352-1` | 16269628344 | 659 | `bd3ff7340f528e23f9349c4d49a370b808ff373170d838de515da80e726f457b` |
| `cath-windows-133-normal-results-48278289352-1` | 16270982994 | 1333 | `81774df4bf4ef4dd72b2ea4d2f49027843affcfd5909ba0302db9ccd32cdc6d3` |

The three JSON files here preserve the original receipt bytes. The normal-results artifact contained only `private-delivery.json` and `normal-gui-upgrade.json`. **It contained no PNGs. No normal GUI unlock or upgrade PASS was established.**

The desktop, existing administrator token and full HTTPS preflight passed. The receipt records the Certificate provider as ready in all four PowerShell operations, verifies the imported CA's exact thumbprint, completes HTTPS with default trust and hostname verification, and verifies all six cleanup actions including exact-CA removal. The same fixture also passed inside the main run.

The encrypted candidate was authenticated and matched the exact 119607585-byte ZIP with SHA-256 `89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40`. Main-run package provenance and creation of the old offline synthetic wallet passed.

The main run then stopped at `old-normal-gui-unlock` with `QAError: Normal shell startup blocked or failed; no security warning bypass`. Its launcher returned no PID receipt. The helper revision suppressed launcher stderr and did not retain the API return/error or whether a security window was visible. This evidence therefore cannot distinguish a launcher exception, a pending normal shell call, or a Windows security dialog. It does not establish an AV/SmartScreen block or a defect in the wallet's unlock/update logic. Neither password entry nor the updater/download/new-version stages were reached.

Defender was unchanged: antivirus enabled, realtime protection disabled, service enabled. No antivirus-clearance claim is made. Fixture cleanup and the workflow's private-file cleanup succeeded.

The next narrow diagnostic adds an atomic launcher status with an allowlisted exception type, ShellExecute return value, GetLastError, hInstApp and process-identity status. It observes fixed security-window indicators without interaction, raw UI text or screenshots. The same exact public .31 startup is checked before RSA generation and private transfer. Normal shell flags, Internet-origin markers and security protections remain unchanged; no security warning is accepted or bypassed.
