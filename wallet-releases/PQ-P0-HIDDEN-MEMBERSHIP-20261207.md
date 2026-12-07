# CATH private PQ — hidden membership and reversible reference ledger

7 December 2026. Research milestone only; not a new release, mainnet transaction format or consensus activation.

Research source commit `cf50ac3aa8293bc09c231630b049f2bcb2921d31`, continuing `49a144b9791f64defaaf853071670eb2c075a5ee`. The new AIR proves membership against a public root instead of publishing the exact spent note commitment. The note, sibling path and index are private witness values. Ownership, integer amount conservation, bit-constrained direction, ordered domain-separated path hashing and stable nullifier are checked in the circuit.

- Three actual hiding STARK proofs verified, including spending a received encrypted note and a valid replay proof against a later root.
- 49 adversarial checks: 21 modified path/trace, 10 modified public statements and 18 encrypted envelope/note checks.
- 18 reference ledger checks: actual proof validation before mutation, global nullifier uniqueness across roots, duplicate outputs, unknown/orphaned roots, bounded capacity, exact rollback and canonical replay. This state machine is isolated, not production LMDB or consensus.
- Latest measured proof: 351612 bytes. With two encrypted recipient/change envelopes: 353974 bytes before framing, above the 149400-byte native limit. Tree depth 8, 256 leaves, 128 initially funded synthetic fixture leaves. This is not a production capacity or anonymity claim. The upstream reported 199-bit classical soundness bound is not an end-to-end quantum security assessment.
- Outstanding: scalable tree, durable native state/rollback, bounded canonical decoding, proof size, private receive/spend key recovery, multi-input accounting, migration/deposit and withdrawal leakage, staking/mining/payout compatibility, independent privacy and cryptographic review. Ciphertext consistency is not constrained by the AIR; recipient key privacy is not independently established.

No production ledger, native limit, public PQ activation height 4657, original genesis, staking height 10000, existing wallet or signing key changes. Source bundle and both research receipts archived and verified on D:. Development wallet 1.0.29 onboarding is unchanged in this step; private receiving is not yet a production feature.
