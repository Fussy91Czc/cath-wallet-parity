# Debian 13 — retained native build provenance follow-up

This is the earlier read-only provenance record. The subsequent [independent rebuild and security review](Debian13-independent-review.md) proceeds without waiting for Microsoft: no sample was submitted and no vendor response is pending. The historical findings below remain unchanged.

**9 December 2026: additional provenance evidence only. The Debian 13 security hold remains unchanged.** This review does not determine whether the Defender detection was correct or a false positive, and does not qualify a new Debian 13 release.

## Newly verified links

A read-only inspection found a retained native build output with exactly the same bytes as the archived RPC described in the [existing security evidence](../1.0.33/Debian13-security-evidence.json):

| Item | Bytes | SHA-256 |
| --- | ---: | --- |
| Retained native RPC output, basename `cath-wallet-rpc-regtest` | 18,606,728 | `aefc744cd0074da9520dcf3fbb09bac5d97eb66b9c921d2a4240b17c28d48476` |
| Retained `CATH-Native-1.2.0-source.zip` | 10,890,196 | `d74fa92f937cce4743b476356c5c7527027616b83f18b3e8dd5d1c681fe3680b` |

The source archive identity matches the asset pinned in the [published 1.0.27 manifest](../1.0.27.json) for the [public native source ZIP](https://lajkto.eu/cath/downloads/CATH-Native-1.2.0-source.zip). This follow-up inspected the retained copy; it did not freshly download that public URL.

The retained native source checkout is clean at commit `8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03`. All **2,257** files in the source ZIP are Git-tracked files and match the corresponding checkout files byte for byte. There are no differing files or archive files missing from the checkout.

The complete checkout tracks **2,665** files. The archive omits **408** of them: **402** files under `tests/`, the RandomX `.gitattributes` and `.gitignore`, and four RandomX audit PDFs. The [machine-readable receipt](Debian13-provenance-followup.json) lists those six non-test omissions exactly. This comparison establishes the archive's relationship to the retained source tree; it does not claim that the archive contains the complete test suite.

## Retained configuration

The associated CMake cache specifies `CATH_NETWORK=mainnet`, `CATH_PQ_PREACTIVATION=ON`, `CATH_PQ_MAINNET_RELEASE=ON`, and `CATH_PQ_RELEASE_HEIGHT=4657`. The recorded founder, staking-devnet and PQ laboratory/rehearsal flags are off. It is a `Release` build for `x86-64`, with `BUILD_TESTS=OFF` and `STATIC=OFF`. Selected cache values are preserved in the receipt. Reading a retained cache is not a new build attestation.

## Method and traceability

The verification ran from **2026-12-09 12:31:59.715841 UTC** to **12:32:00.109748 UTC**, using SentinelX `sentinel_script_run`, result ID `script_job_cda733a2a459487cbdc20999bf08a17e`, with exit code **0**. It read file bytes and ZIP entries, calculated SHA-256, read Git status and file inventory, and inspected selected cache values. No payload was executed. Host identifiers and private absolute paths are omitted from this public report.

## What remains unproven

- The exact quarantined extraction is still unavailable. These observations identify the archived RPC and retained build bytes, not the missing quarantined copy.
- No fresh native build or independent reproducibility comparison was performed. Matching a source archive, a clean checkout and a retained executable does not prove a source-to-binary mapping.
- No vendor verdict, independent malware scan or external submission was obtained. The [Microsoft submission status](../1.0.33/Debian13-submission-status.md) is unchanged.
- No quarantine, security setting, production wallet, mainnet parameter, published package or release channel was modified by this review.

The next substantive gate is the accountable security decision described in the [Debian 13 security hold](../1.0.33/Debian13-security-hold.md): vendor analysis of an exactly identified sample, or a separately reviewed and reproducible replacement build with documented provenance and appropriate independent scanning. Actual isolated Debian 13 upgrade qualification follows that decision. These new provenance links do not clear the existing binaries or lift the hold.
