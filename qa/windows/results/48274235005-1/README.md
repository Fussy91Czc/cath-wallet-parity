# First encrypted Windows QA run: delivered, fixture setup failed

Run [48274235005](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48274235005), attempt 1, tested workflow commit `2140479f03ab451a886a651759c83143d6baa024` on 9 December 2026. Job ID: `148199678307`.

The original result artifact was `cath-windows-133-normal-results-48274235005-1`, artifact ID `16269166555`, 979 bytes, SHA-256 `682b9083833b23e48ff1d5dd4260a12e0de33d30ce6430a8a32926171d1917c4`. Its two JSON entries are preserved here byte for byte.

## What completed

- Hosted Windows desktop preflight and original Defender-state capture.
- Authenticated decryption and exact new-candidate size/SHA verification: 119607585 bytes, `89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40`.
- Package provenance checks and creation of the old version's empty synthetic wallet.
- The workflow's private temporary-file cleanup step.

## Failure boundary

`normal-gui-upgrade.json` records `status: failed`, `phase: disposable-https-fixture`, and `failure_type: TimeoutExpired`. Both normal GUI launches occur after that phase in the tested helper, so neither GUI unlock, browser download nor program replacement ran. No GUI PNG was produced. This is not a wallet-unlock failure or a normal-upgrade PASS.

The timeout-capable subprocesses in that fixture phase were the old helper's `certutil` import and removal of the temporary CurrentUser Root certificate. The historical receipt did not record their substeps, and a cleanup timeout could replace the original exception. It therefore cannot establish which of those commands first timed out or prove that a particular dialog was shown.

Microsoft documents that a CurrentUser Root import can require a security-warning confirmation. The subsequent reviewed helper change uses the documented LocalMachine Root import with the disposable runner's already available administrator token, records exact setup/cleanup substeps, preserves the primary error, and completes a small verified HTTPS setup/teardown check before key generation. That change's runtime result must be evaluated separately; it does not change this failed receipt.

## Protection state

Defender was unchanged: `AntivirusEnabled=true`, `RealTimeProtectionEnabled=false`, `AMServiceEnabled=true` before and after. No antivirus-clearance claim is made. The fixture change does not turn protection off, alter exclusions or dismiss a wallet/SmartScreen warning.

## Sources

- [Original workflow run](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48274235005)
- [Microsoft CurrentUser Root warning example](https://learn.microsoft.com/en-us/troubleshoot/developer/visualstudio/installation/warnings-untrusted-certificate)
- [Microsoft Import-Certificate](https://learn.microsoft.com/en-us/powershell/module/pki/import-certificate)
