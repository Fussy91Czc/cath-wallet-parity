# Debian 13 wallet security hold — 9 December 2026

## Decision

**Do not publish Debian 13 version 1.0.33 or describe the previous Debian 13 packages as cleared by this audit.** On a Windows QA workstation, Microsoft Defender quarantined a `cath-wallet-rpc` file while unpacking a CATH Wallet package intended for Debian 13. No detection was reported by Debian itself. This Windows alert is not a confirmed malware verdict; classification remains unresolved. The exact quarantined file is unavailable for independent hashing and was not restored.

A fresh static comparison establishes that the RPC inside the candidate 1.0.33 package is byte-identical to the RPC inside the public 1.0.31 package and the retained 1.0.27 package. Consequently, leaving the updater on 1.0.31 does **not** by itself resolve the security question. This is a package-provenance finding, not a finding that those public packages are malware.

## Evidence collected in this review

### Defender status

Read-only queries used `Get-MpThreat`, `Get-MpThreatDetection`, and `Get-MpComputerStatus`. No security settings were modified.

| Field | Observed value |
| --- | --- |
| Detection name | `Trojan:Linux/CoinMiner.MK!MTB` |
| Threat ID | `2147983715` |
| Severity ID | `5` |
| Initial detection, UTC | `2026-12-09T05:59:17.827Z` |
| Last status change, UTC | `2026-12-09T05:59:38.453Z` |
| Action success | `true` |
| Threat status ID | `3` |
| Is active | `false` |
| Did threat execute | `false` |
| Original flagged file present | `false` |
| Antivirus enabled | `true` |
| Real-time protection enabled | `true` |
| Signature version | `1.465.8.0` |
| Signature update, UTC | `2026-12-08T18:03:31.000Z` |

The recorded resource was `Debian13-root/opt/cath-wallet/bin/cath-wallet-rpc` in a private QA extraction. Machine identifiers and absolute workstation paths are intentionally omitted from this public report. The earlier local release-gate receipt also records successful quarantine events 1116 and 1117. This review independently confirmed the threat/detection state, enabled protection and missing original file; it did not re-read the Windows event log.

Inactive status and the reported absence of execution are **not** a false-positive determination. They describe the recorded state and remediation, not the software's safety.

### Package provenance

The verifier read the package data and control archives through `dpkg-deb` into memory. It did not extract, install or execute any package payload. Payload comparison included entry names, types, permissions, ownership, size, link target and file SHA-256. Modification times were excluded because they do not establish executable identity.

| Package | Bytes | SHA-256 |
| --- | ---: | --- |
| `CATH-Wallet-1.0.27-Debian13-amd64.deb` | 8,580,960 | `093402dc9508dce08b4d91db8373d20e3ebe96c3d008d425ade9d62bacf39090` |
| `CATH-Wallet-1.0.31-Debian13-amd64.deb` | 8,609,568 | `d1101ff63e52013a235faa6134f7f30bbd8aedf4e1fbc487aba29cd47796d91b` |
| `CATH-Wallet-1.0.33-Debian13-amd64.deb` private candidate | 8,611,688 | `18069636654c4bf82bf1ee1ccc8d8d6067f1c6703fc179427e2eb2ab300c1bb7` |

Fresh complete HTTPS reads of the public [Debian 13 version 1.0.31 archive](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.31-Debian13-amd64.deb) and [version 1.0.27 archive](https://lajkto.eu/cath/downloads/CATH-Wallet-1.0.27-Debian13-amd64.deb) both returned HTTP 200 and the exact sizes and hashes in the table. These match the local archives whose RPC contents were inspected. No downloaded payload was written or executed during these checks.

All three inspected archives contain an RPC file of 18,606,728 bytes with SHA-256:

```text
aefc744cd0074da9520dcf3fbb09bac5d97eb66b9c921d2a4240b17c28d48476
```

Between 1.0.31 and 1.0.33:

- Both payload archives have 129 entries.
- The only changed payload entry is `./opt/cath-wallet/bin/cath-wallet` (the GUI).
- The RPC bytes, permissions and ownership are unchanged.
- The control archives contain only the directory entry and `control`; no package-maintainer installation scripts are present in either archive.
- An independent line-by-line control-text diff found only `Version: 1.0.31-1` changing to `Version: 1.0.33-1`.

GUI SHA-256 changes from `8dc31ddf30d37a1b2de61ddc77b83dd4598dcb1f63ef3a2fc2997c494f8ead10` to `978c1ac0976224caadb4f48b906d8c9bd6b4fab690c0c84e94020beb743e9a37`.

The packaging receipt agrees with the independently observed archive hashes and reports the same single GUI payload change. Earlier build notes describe reuse of the native RPC. These facts establish **archive lineage**. They do not establish a reproducible mapping from a reviewed native-source commit to this particular RPC binary.

## Limits of this evidence

1. The archived RPC hash is not an independently measured hash of the exact quarantined extraction. The flagged path makes a relationship plausible, but its missing bytes prevent proving that relationship in this review.
2. No antivirus vendor analysis, updated-signature clearance or independently reproducible native RPC build is included.
3. This review did not execute the suspect RPC, scan real wallets, restore quarantined files, change antivirus exclusions, modify published archives or publish a new Debian package.
4. Existing successful wallet tests and the fact that the software includes mining functionality cannot determine whether this detection is correct.
5. These findings concern the inspected Debian 13 package line. They do not automatically classify other platform binaries, whose hashes differ.

## Evidence required before release

- Resolve the detection through an accountable security review: provide Microsoft with the exact publicly distributed package/sample identity and the detection details, preserve the resulting submission ID and verdict, or establish a separately reviewed and reproducible replacement build with documented source/toolchain provenance and appropriate independent scanning. This report does not authorize an external submission or uploading private material.
- Keep the distinction between the archived RPC and the unavailable quarantined copy explicit. A vendor verdict for a different hash is insufficient to identify the missing copy.
- After security clearance, run the actual older-wallet upgrade in an isolated Debian 13 environment using synthetic zero-balance data; verify address/key/contact preservation, GUI startup and the platform-specific updater path.
- Publish any replacement under a new immutable artifact identity. Do not silently replace the bytes of an existing release file.

Until the decision is supported, keep the Debian 13 candidate on hold and communicate that previous Debian 13 packages are not cleared by this review. Temporarily suspending the Debian 13 updater/download recommendations is justified because the verified public 1.0.27 and 1.0.31 packages contain the same archived RPC under review. Older historical versions were not examined and must not be presented as presumed safe fallbacks. Preserve immutable release bytes and evidence; coordinate user-facing link changes separately. If the legacy updater scans all HTML links, removing only the newest recommendation is insufficient: historical Debian 13 links can still be selected.

## Official references

- [Microsoft: Get-MpThreatDetection](https://learn.microsoft.com/en-us/powershell/module/defender/get-mpthreatdetection) documents that the cmdlet returns active and past detections.
- [Microsoft Security Intelligence: submit a file for malware analysis](https://www.microsoft.com/en-us/wdsi/filesubmission) provides a software-developer submission route for suspected incorrect classifications.
- [Microsoft: submission guide](https://learn.microsoft.com/defender-xdr/submission-guide) describes the analysis submission process.

These references explain the evidence and escalation route. They are not vendor findings about CATH.
