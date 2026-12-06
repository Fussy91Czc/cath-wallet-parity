> Historical overlay for Native 1.1.0 only. For new deployment use [Easy Pool 1.2.0](README.md). Do not apply this overlay to 1.2.0.

# CATH pool mining hotfix 1.1.3

This is a **mining source overlay** for the existing CATH operator kit. It repairs share difficulty handling for SHA-256d, Scrypt and RandomX in POOL and SOLO modes, and brings the pool-side job handling into line with the already released CATH Node 1.1.0.

It is not a new complete operator distribution or a replacement payout implementation. Keep the existing operator kit, configuration and runtime.

## What changes

- Each authenticated mining session receives its own share difficulty. A small miner can submit ordinary shares without first meeting a fixed fraction of the network block difficulty.
- Difficulty adapts after 60 seconds or eight accepted shares, targeting an approximately 15-second share interval within bounded adjustments.
- Share difficulty can continue adapting while a lane already has its winning proof and the HTP round waits for another algorithm. The completed lane's native template and proof remain fixed.
- The pool preserves independent per-lane job timestamps, including RandomX MANA binding and reconciliation of confirmed native rounds.
- Ordinary share acceptance, native block validity and MANA receipt validity retain separate thresholds. Easier ordinary shares do not become valid native blocks or MANA receipts.
- The operator installer and node launcher refer to the existing Node 1.1.0 release. The signer source remains separately pinned; it is not substituted for the node binary.

Native consensus, native proof-of-work hashing, fees and payout processing are not changed by this overlay. The portable public entry point remains `python3 pool/cath_pool.py ... --config pool/operator.local.json`. Internal engine entry points are not the supported operator interface.

## Compatible starting points

The overlay contains exact SHA-256 guards for:

- The published `CATH-Operator-1.0.0-rc2-payout-1.1.2.zip`.
- The reviewed `Fussy91Czc/cath-wallet-parity` source at commit `7f60c36a808a21f92bc542a65661b24f05ea723a`.

It selects the appropriate launcher and asset-catalog variant without overwriting unrelated catalog entries. Every target must match a supported original hash or the exact already-installed hotfix hash. Unknown local modifications, missing original files and symlinked target paths are rejected before any source replacement.

Both running mainnet replicas must use **CATH Node 1.1.0**, which implements the lane retarget activation at height **1561**. This overlay does not replace a running node binary. Its node archive reference is:

- `CATH-Node-1.1.0-linux-x86_64.tar.gz`
- Size: `7484058` bytes
- SHA-256: `7cd624c18d35a7f9daff1f06433a2e6b21d85e19610b14155021f5a538192d5d`

Existing `pool/operator.local.json` is preserved by the operator installer. An existing configuration causes that installer to return without upgrading its old node path or services; verify and upgrade those nodes through your existing node-management procedure first.

## Applying the overlay

Verify the downloaded hotfix ZIP against its separately published SHA-256 checksum. Extract the hotfix into a separate directory; do not extract its payload directly over your operator installation.

From the extracted hotfix directory, first verify the complete proposed update:

```sh
python3 apply-hotfix.py --root /path/to/your/operator-kit
```

The default command performs a read-only check. After it reports the expected source files, apply the same reviewed payload:

```sh
python3 apply-hotfix.py --root /path/to/your/operator-kit --apply
```

The installer validates all payload and original hashes, backs up the replaced public source files below `hotfix-backups/`, and replaces only the listed code/documentation files. A failed replacement triggers rollback of its own completed changes. Repeating the command on an unchanged, fully updated tree is a no-op.

The overlay installer does not start, stop or restart services. After a successful source update, activate the pool code through the process manager used by your own Stratum service, then verify actual accepted shares on each algorithm. Preserve the existing runtime, ledger and operator wallet.

For a new independent installation, apply the overlay to the supported extracted operator kit before running its documented installer. The updated build dependencies and node/signer version checks are described in the operator guides.

## Miner compatibility

Classic Stratum clients must honor `mining.set_difficulty` when deciding which ordinary shares to submit. They must continue to use the native `nBits` from `mining.notify` when constructing the hashed header.

A client that additionally caps its ordinary share target at four times the native block target will ignore easier assigned shares. Remove that client-side cap while retaining native block target validation. This was the separate issue in LAJKTO's custom desktop SHA-256d/Scrypt CPU worker; the machine-specific worker is not distributed in this operator overlay. Standard RandomX clients use the advertised job target.

For that custom worker's classic-algorithm branch, the concrete change is:

```diff
- self.threshold = min(MAX_TARGET, 4 * (self.block_threshold + 1) - 1,
-                      int(DIFF1[self.algo] / self.difficulty))
+ self.threshold = min(MAX_TARGET, int(DIFF1[self.algo] / self.difficulty))
```

Keep the existing `self.block_threshold`, native header construction and block-solution check unchanged. Back up the custom worker, check its Python syntax and activate its updated process; this operator overlay does not edit or restart external miner clients.

An accepted share proves submitted mining work. It is not a confirmed payout, and a connected worker count alone does not prove that the miner is successfully submitting work.

## Payout policy: official service and portable kit

| Rule | Official LAJKTO service | Portable operator kit after this mining overlay |
|---|---|---|
| Minimum miner payout | 100 CATH = 10000000000 atoms | Existing 20 CATH policy remains |
| New payout batches | Hourly, every 3600 seconds | Existing per-round processing remains; no hourly scheduler is added |
| Retries and recovery | Original journals checked every 20 seconds; backlog groups up to 32 rounds | Existing payout implementation remains; this overlay does not add the official grouped recovery worker |
| Maturity | 60 confirmations checked on both nodes | Existing 60-confirmation checks on both nodes remain |
| POOL / SOLO fee | 1% / 2% | Existing 1% / 2% policy remains |

The official service's `scheduled` state is ordinary waiting for its next hourly window. These official recovery/scheduling rules are documented to avoid confusing them with the unchanged portable payout implementation.

## Validation scope

The hotfix is reviewed against the pinned public operator source and its public payout fixtures. Compatibility checks cover the public wrapper contract, POOL/SOLO accounting, independent lane job rotation, MANA timestamp/threshold separation and preserving native block targets. The overlay and installer checks use isolated temporary files and fixture services; they do not send payments or operate an existing ledger.

Run the portable mining fixtures from the operator-kit root:

```sh
python3 pool/engine/qa/mining_vardiff.py
```

The live LAJKTO mainnet SOLO suite completed on **3 December 2026 at 06:44:50 Europe/Prague (UTC+01:00)**. It ran the algorithms sequentially using **one CPU mining thread** and received these real Stratum acknowledgements:

| Algorithm | Accepted shares | Rejected | Stale |
|---|---:|---:|---:|
| SHA-256d | 2 | 0 | 0 |
| Scrypt | 2 | 0 | 0 |
| RandomX | 2 | 0 | 0 |

These are accepted mining shares, not claimed block discoveries or payout confirmations. The live test covers the official service's deployed mining path; the portable source compatibility is checked separately by the isolated fixtures above.

## Česky

Tato oprava mění těžbu a kompatibilitu s již vydaným uzlem 1.1.0. Nepřenáší do přenosné sady samostatný výplatní systém oficiálního LAJKTO poolu. Oficiální LAJKTO používá minimum 100 CATH a hodinové dávky; původní přenosná sada i po této těžební opravě zachovává své minimum 20 CATH a původní vypořádání. Oprava nemění ledger, peněženku, vlastní konfiguraci ani stav služeb.

