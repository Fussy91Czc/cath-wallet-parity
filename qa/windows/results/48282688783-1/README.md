# Installed OS shell control passed; public wallet launch remained pending

Run [48282688783](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48282688783), attempt 1, workflow commit `58c1da4e5605e5a98e9bd26fe4c8ee8416456094`, job `148229127098`, 9 December 2026.

The original preflight artifact has ID `16273456931`, 1460 bytes, SHA-256 `faee87f878717cd3fb37ab30fbab31bdc3b564aff7d916cbb6bde86ab04de8fa`. The unchanged `preflight.json` has SHA-256 `7780dd84c901575c5536225d4364559efe330c822b417a7bbe8e40e345aa7053`.

The installed OS Notepad passed through the same normal `ShellExecuteExW` helper. Its API call returned a process in 219 ms, COM initialization and cleanup passed, and the actual window was visible, foreground-capable and closed cleanly. The child was in session 2, WinSta0, on the Default thread/input desktop with a shell window present. The system executable and its Internet-zone metadata were not modified.

The exact public .31 ZIP was then checked with its preserved Internet-origin marker. Its shell call remained pending for 120,015 ms and returned no PID. The read-only snapshot found zero matching exact-path target processes and zero visible target windows; process enumeration was partial, so those zero counts are not absolute proof of absence. None of the three fixed visible security-window indicators was found. The desktop indicators in this revision were recorded before the shell call, so they cannot rule out a later secure-desktop transition.

The generic hosted desktop/shell path is therefore demonstrated by the OS control. The cause of the public wallet's pending shell operation remains unresolved. This receipt does not establish an AV block, a wallet-code failure, or a GUI-upgrade PASS.

HTTPS setup/default-trust request/teardown passed, owned public-probe settings/profile cleanup passed, and Defender was unchanged. No password, screenshot, RSA recipient or private candidate transfer was involved.

The next narrow diagnostic records desktop state again after the wait, exact-file signature metadata and bounded matching events from existing Windows security logs. It changes no log configuration or protection. A single desktop PNG is permitted only during this public preflight before private bytes, wallet keys or password entry; it is retained in a separate diagnostic artifact, never in the five-file normal-upgrade result. No security UI is accepted or bypassed.
