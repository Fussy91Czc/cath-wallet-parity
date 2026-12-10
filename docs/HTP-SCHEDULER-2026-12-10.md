# CATH HTP pool scheduler — patch 1.0.0 (2026-12-10)

## Deployment status

The patch is tested and copied to the production pool source. **Activation is pending a privileged restart of cath-pool-mainnet.service.** The attempted ordinary service restart returned "Interactive authentication required". The running process therefore still has the previous code loaded. No performance improvement or newly mined round is claimed for this patch yet.

## Problem and change

The previous timeout selector rotated through ranked pair masks and the full mask every 30 seconds. A deterministic reproduction selected 3, 3, 5, 7, 3, 6, 3 over the first 180 seconds, even when pair 3 already held a valid proof. Because proof templates are specific to both parent and mask, this divided work among incompatible partial rounds.

The patch:

- introduces **POOL_TIMEOUT_SECONDS = 300** for the pool's decision to issue new two-lane jobs;
- leaves Python and native historical consensus timing unchanged at 180 seconds;
- ranks the initial pair by remaining expected work, lane targets and accepted share work;
- retains the selected pair while its missing lanes continue contributing accepted work;
- switches only to an already complete pair, or to a fully working alternative after the current pair has lost accepted work;
- uses a bounded five-minute window of minute buckets, so lack of work is confirmed conservatively after approximately five to six minutes;
- does not interpret a long wait for a block solution as an outage;
- retains the selection through same-parent template invalidation, and selects afresh for a new parent;
- retains a validated same-parent pair after a temporary template RPC failure, including restoring the corresponding selector state;
- reports timeout_seconds, eligible_at, active_mask and active_lanes in the public status JSON under htp_scheduler.

The 300-second threshold governs new pool job issuance. Existing stored proofs with valid timestamps between parent +180 and +299 remain eligible submission candidates. No proof is rewritten, deleted or combined with a proof for a different mask.

## Why native 180 seconds is unchanged

The distributed native source uses the same round_timeout constant in historical timestamp validation and difficulty replay. Changing that constant unconditionally would change validation of the existing chain.

Read-only checks on both production replicas confirmed the same historical pair at blocks 3680–3681, after parent 3679:

| Item | Value |
|---|---:|
| Parent timestamp | 1796339153 |
| SHA-256d proof delay | 239 seconds |
| Scrypt proof delay | 188 seconds |
| Round closure delay | 239 seconds |

The final block hash is 465f24683856ef7f9529209e2543e6ab9fd0e717b2fcf692579a504c0f356831. In the inspected header range 3600–4050, 51 two-block rounds closed after 180–299 seconds.

Both existing replicas also returned valid new mining jobs for all three pair masks after the proposed 300-second scheduling threshold: six successful read-only requests. This verifies job preparation, not a new block submission or a live exact-boundary test.

The deployed cathd binary is unchanged, with SHA-256:
6d47fbc78edf8c6d75c2d967a781f726f7064ea5582c2be65766c9b6c0464b42.

The server binary and the downloadable Linux release have different hashes; a reproducible mapping of the server binary to the published source ZIP was not established. The preservation claim relies on the unchanged live binary, existing on-chain headers and direct replies from the running replicas.

## Verification

Run the focused suite from the repository root:

```bash
python3 -B -m unittest discover -s tests -p 'test_*htp*.py' -v
python3 -B -m unittest discover -s tests -p 'test_timeout_rounds.py' -v
```

All **28 tests** passed locally and in the staged server environment using the server's existing Python dependencies:

- 15 selector regressions cover the original 30-second switching, stable and fluctuating work, partial proofs, target/rate selection, no block for an hour with ongoing shares, true work loss, recovery without flapping, completed disconnected lanes, no viable alternative, parent changes and reset/reconstruction.
- 13 integration regressions use the actual pool, accounting and job classes with SQLite in memory. They cover the 299/300 boundary, legacy timing, RPC failures, target/parent validation, exact proof preservation, existing 180-second proofs, mask separation, job routing and late-share deduplication.
- The two principal switching regressions fail against the original selector, demonstrating that they detect the original defect.

No live mining proofs or transactions were submitted by the test suite.

After the code was copied, hashes confirmed that cathd, htp.py, accounting.py, cath_payout.py and mainnet_nodes.py were unchanged. All 5,740 previously captured full-round proof rows and all 2,421 pair-proof rows matched their previous row digests. Normal live work can append further rows.

Both native replicas, the old running pool process and the hourly payout timer remained active. Existing processing metrics were 20 acknowledgements, zero processing failures and zero retries; these are pre-activation metrics, not patch performance evidence.

## Activation and rollback

Production source was checked against its exact old SHA-256 before replacement. Both edited files have timestamped backups, validated candidates, test output and a code-only rollback. The two-file installation is ordered to keep imports compatible and restores originals if file replacement fails.

Activation requires:

```bash
sudo systemctl restart cath-pool-mainnet.service
```

After activation, verify a new pool process, ready=true, htp_scheduler.timeout_seconds=300, a stable pair for a healthy parent, accepted work on all participating lanes, replica agreement and ordinary payout operation.

The rollback restores only the two source files. **It never restores an old wallet or ledger database.** The pool must be restarted after a rollback too.

The production module has an additional CLI entry point. This repository change preserves the repository's existing module shape and does not copy that server-specific CLI into the public module.
