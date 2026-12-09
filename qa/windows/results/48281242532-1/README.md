# COM initialization succeeded; public wallet shell call still pending

Run [48281242532](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48281242532), attempt 1, workflow commit `7b07989b674e9388479aa9d8be89288f78de8296`, job `148224079838`, 9 December 2026.

The original artifact is `cath-windows-133-preflight-48281242532-1`, ID `16272771759`, 1082 bytes, SHA-256 `633cf728184b55ba4c4900a07b24b1519c95c7a486b1e4b65253512be2b7466b`. `preflight.json` preserves the original bytes, SHA-256 `3b50496fae9173c7f001e0a8742dd150e48db21623eca89ccc6be8c95ea9c67e`.

Desktop and the full default-trust HTTPS fixture/cleanup passed. The separate shell child successfully initialized COM with STA and DISABLE_OLE1DDE: `com_initialized=true`, HRESULT `0` (`S_OK`). The exact public .31 package then remained in `ShellExecuteExW` for 40,140 ms, with no API return or wallet PID. The launcher was still running when the bounded probe stopped it.

Read-only enumeration completed but found none of the three fixed visible security-window indicators. That result does not prove security UI was impossible or identify the shell dependency being awaited. The successful COM initialization did not resolve the observed wait in this run. No AV/SmartScreen block or wallet-code defect is established.

No password or screenshot was involved. Owned CATH profile/settings cleanup passed and Defender remained unchanged. RSA generation, candidate delivery and normal old-to-new GUI testing were skipped. The result is a blocked startup preflight, not a GUI-upgrade PASS.

The next bounded diagnostic compares the same launcher against the installed OS Notepad, without modifying that system executable or its zone metadata. It records only allowlisted session/desktop/shell indicators. Only a successful system baseline permits one public .31 startup wait extended to 120 seconds; the full upgrade assertions and security behavior remain unchanged.
