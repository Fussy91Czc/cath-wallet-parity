# Confirmed SmartScreen startup hold; Windows .33 remains unpublished

Run [48284744084](https://github.com/Fussy91Czc/cath-wallet-parity/actions/runs/48284744084), attempt 1, workflow commit `239ab9e107532631ae0af8aa42852efa0bc247f5`, job `148236287977`, 9 December 2026.

**The original desktop PNG shows a Microsoft Defender SmartScreen unrecognized-app warning during the exact public .31 startup probe.** The new .33 build remains complete but unpublished and unqualified for normal old-to-new GUI upgrade. No password, wallet keys, RSA recipient or private candidate transfer was involved in this run. No security UI was accepted and no protection or Internet-origin marker was changed. Further runtime attempts stopped after the warning was visually confirmed.

## Original evidence

| File / original artifact | Bytes | SHA-256 |
|---|---:|---|
| `preflight.json` | 5275 | `b2382605dd98957731196943f7bb0dc8a1fa5ef69428a2d953e0bc9e5f3ffeae` |
| `startup-desktop.png`, 1024 × 768 | 149667 | `2908d7ab5a5ae6fdb0a790fe73c06ea840db2a5c880d6d24bea1b6e53801bcf8` |
| Preflight artifact `16274625634` | 1858 | `5d992106ff74ff2a6076c64cf4ac95efb3531061be7166f6bf8728f58e2dfe4c` |
| Desktop artifact `16274196945` | 146572 | `6ffac200b368a09ef972e61459dd1b3bb8af2308430ea2610ff275ff5307d61d` |

The JSON and PNG preserve the original bytes. The two artifacts belong to this exact run/head. Their digests and the original PNG were independently checked by the Windows QA agent and coordinating agent/root; [the structured visual-review record](visual-review.json) records both inspections.

![Original disposable-desktop diagnostic before wallet secrets](startup-desktop.png)

The visible panel says **Windows protected your PC** and identifies Microsoft Defender SmartScreen as preventing an unrecognized application from starting. The displayed app name is not expanded in the image; attribution to the .31 startup attempt follows the isolated test sequence. The exact attempted public ZIP is SHA-256 `bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c`, and its executable's signature diagnostic reports `NotSigned`. This is a reputation warning, not a malware verdict.

## What the receipt establishes

The installed OS Notepad control passed the same shell API, visible-window, foreground and close checks. The CATH shell call remained pending for 120,172 ms. Before and after that wait, the observed child thread/input desktop remained Default in session 2, WinSta0, with a shell window present. The screenshot provides the blocking UI evidence that the earlier fixed-name detector missed.

In particular, the receipt's three fixed-title/process flags are false **because that detector missed this UI**, not because no security UI existed. No matching target event was found in the bounded existing AppLocker, CodeIntegrity or Defender queries, and the SmartScreen debug log was disabled. Those event-query results do not negate the visible warning. Logs were not enabled or reconfigured.

The HTTPS fixture, trust-store cleanup and owned public-profile/settings cleanup passed. Defender remained at the original hosted-image state. No antivirus-clearance claim is made. Neither the old normal wallet unlock nor the updater/browser/new-wallet stages were reached. This desktop diagnostic is separate from the three normal wallet-window images required for release qualification and cannot substitute for them.

## Conditions to resume

Resolve the Windows distribution/reputation prerequisite through a legitimate publisher/distribution path while retaining Windows security controls and download-origin metadata. A stable publisher identity and valid code signing are relevant, but a new OV/EV-signed binary can still warn; a self-signed certificate is not a reputation solution. Signing alone does not promise immediate recognition. See [Microsoft's developer guidance](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation). No Windows file was submitted to an external review portal in this work.

If signing or packaging changes the executable or ZIP, record new size/SHA values, source/build provenance and package-difference evidence before qualification; do not inherit claims for different bytes. Once normal Windows startup is possible without changing protection settings, removing Internet-origin metadata or accepting a security override, repeat the complete isolated .31 → .33 normal GUI/updater/browser test and independently review its three actual wallet-window images. Until those conditions pass, retain `runtime_qa.status=pending`, `qualification.decision=pending`, the unpublished candidate and the unchanged Windows feed. No new ZIP or access request from the user is needed to preserve the existing build and evidence.
