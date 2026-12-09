# Certificate-provider failure identified before receiving private bytes

Run [48277593870](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48277593870), attempt 1, workflow commit `18bdc04f86529bda050a76dfcb2d3085418e6d91`, job `148211309056`, 9 December 2026.

The original artifact is `cath-windows-133-preflight-48277593870-1`, ID `16270284282`, 712 bytes, SHA-256 `795040541d2c4ad35620679f0b42a8c83d3c5c23d772539051ba6a272831641f`. `preflight.json` preserves its original JSON bytes, SHA-256 `6ed88b5eb2305aae64894266485bf0fc8bcef036a624976c9dbd673ea736e354`.

The desktop and existing administrator-token check passed. The preflight failed during `ca-import`, before thumbprint verification, with these sanitized fields:

| Field | Exact result |
|---|---|
| Exception type | `System.Management.Automation.DriveNotFoundException` |
| HRESULT | `-2146233087` |
| Category | `ObjectNotFound` |
| Fully qualified error ID | `DriveNotFound,Microsoft.CertificateServices.Commands.ImportCertificateCommand` |

This identifies a missing PowerShell drive during the fixture's import command. It is not evidence that the wallet rejected an upgrade or that Windows denied trust-store access. The revision subsequently fixes the Windows PowerShell child environment and initializes the standard Certificate provider before each trust-store command. It neither requests elevation nor changes TLS verification or security protections.

The original receipt reports six cleanup actions as passed. Its CA absence check used `Test-Path` without first proving the Certificate provider was available; that historical boolean cannot independently prove certificate absence. The original bytes remain unchanged. The provider fix makes a missing provider or drive a terminating failure during absence checks and removal, rather than treating it as absence.

Defender state was unchanged: antivirus enabled, realtime protection disabled, service enabled. No antivirus-clearance claim is made. Recipient generation, encrypted delivery, wallet creation and normal GUI testing were skipped. This run requested no private ZIP and establishes no GUI-upgrade result.
