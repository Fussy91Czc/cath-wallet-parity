# Public baseline shell call remained pending before private handoff

Run [48280464994](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48280464994), attempt 1, workflow commit `cd7aad8afec4f2265776169861e545a762ff859a`, job `148221344877`, 9 December 2026.

The original artifact is `cath-windows-133-preflight-48280464994-1`, ID `16271349526`, 1064 bytes, SHA-256 `7d20e6f9df4dc9cd4ec0fe9b01c68f31c744198fcb6cc0c280758daee8e35719`. `preflight.json` preserves the original bytes, SHA-256 `cf8f42ed762cc54d561288ce6cbb6431a703fa028ec99c1fa8aee73fe7a238d2`.

Desktop and full HTTPS setup/verified-request/teardown passed, including all four provider-ready PowerShell operations and six fixture cleanup actions. The new early startup probe verified and extracted the exact public .31 ZIP, preserving its Internet-origin marker, before requesting a private candidate.

The launcher receipt records `shell-execute-pending` for 40,125 ms: the launcher remained alive, `ShellExecuteExW` had not returned, and no wallet PID had been returned. This distinguishes the observed wait from a recorded Python/ctypes exception. Read-only window enumeration completed and detected none of the fixed indicators for an owned dialog, an Open File security warning, or a visible SmartScreen window. These negative indicators do not establish that no security/UI or shell dependency existed; they do not prove an AV block or identify the cause of the pending call.

No password was entered, no screenshot was taken, and the startup probe's owned settings/profile cleanup passed. Defender was unchanged: antivirus enabled, realtime protection disabled, service enabled. No antivirus-clearance claim is made. RSA generation, encrypted delivery and the main GUI-upgrade test were skipped; no private ZIP was requested.

The narrow following change corrects documented Windows API usage by initializing COM in the separate shell child with `COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE`, recording the HRESULT, and balancing a successful initialization with `CoUninitialize`. The existing `SEE_MASK_NOASYNC`, normal shell open verb, Internet-origin markers and all security protections remain unchanged. This API correction does not itself establish that missing COM initialization caused the observed wait.

Reference: [Microsoft ShellExecuteExW initialization guidance](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shellexecuteexw).
