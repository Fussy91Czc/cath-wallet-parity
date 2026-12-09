# HTTPS preflight rejected before receiving private bytes

Run [48276915261](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48276915261), attempt 1, workflow commit `33e74fd532f6c8c1496f77f2a462a2df5e4660ee`, job `148208978188`, 9 December 2026.

The original artifact is `cath-windows-133-preflight-48276915261-1`, ID `16270168764`, 574 bytes, SHA-256 `a365c973513b58eaff4bca20a5f7ba76d05f504a7304bc505fe30dbac93fad22`. `preflight.json` preserves its original JSON bytes.

The real desktop and the existing administrator-token check passed. The preflight stopped at `ca-import-and-thumbprint-verification` with `QAError: QA LocalMachine CA import failed`. This was a nonzero PowerShell result, not a timeout. That helper revision combined import and thumbprint lookup, so this receipt cannot distinguish which command failed or establish its underlying Windows error.

The original receipt reports six cleanup actions as passed, including the CA absence check and deletion of generated certificate/key files. Its CA check used `Test-Path` without first verifying the Certificate provider. The later diagnostic run `48277593870` exposed a missing `Cert:` drive, so that historical boolean is not independent proof that the exact temporary CA was absent. The receipt is preserved unchanged; the subsequent provider fix requires a usable Certificate provider and terminating errors for every trust-store operation, including cleanup. Defender state was unchanged: antivirus enabled, realtime protection disabled, service enabled. No AV-clearance claim is made.

Key generation, encrypted delivery and the normal GUI step were skipped. No private candidate was requested or transferred for this run, no wallet was created, and no normal GUI result artifact exists. The early fixture gate therefore prevented another unnecessary candidate transfer.

The next diagnostic revision separates import from certificate lookup and records only exception type, HRESULT, error category and fully qualified error ID. It does not expose arbitrary PowerShell stderr, exception messages or environment values, and does not change the trust mechanism, privileges or TLS verification.
