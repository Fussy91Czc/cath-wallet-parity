# CATH — P0 private PQ and new wallet protection

7 December 2026. Development milestones, not a released wallet or private mainnet activation. Public wallet remains 1.0.27. Android 1.0.28 recovery repair remains separate and pending mobile verification.

## Priorities
- Private PQ amounts, balances and unlinkable receipts/spends. Private is the default for genuinely new wallets. Public disclosure is explicit opt-in; previously disclosed records cannot be hidden retroactively.
- Prepare independent PQ keys during wallet creation, not ordinary unlocking or restoration. Preserve all existing keys, backups and funds. An authenticated backup is required; ordinary incoming coins are not made PQ protected simply by key generation.

## New-wallet milestone
Development Wallet 1.0.29, commit `22d13fa17e414dfd8d24cba7aea5c6b73847b05b`. Native creation event triggers key/backup onboarding; nonsecret pending marker survives reopening; old or restored wallets do not generate another identity. Public PQ receiving address display/copy requires explicit public preference. Linux 35/35 regression suites passed, including genuine wallet creation/restore and real QML recovery tests. Not yet built and tested on all other platforms.

## Private transaction research
Research commit `49a144b9791f64defaaf853071670eb2c075a5ee`. ML-KEM-768, HKDF-SHA-512 and AES-256-GCM encrypted note receipt and change; local commitment verification; subsequent proof spends the recovered test note. 18 negative envelope/note checks, nine mutated public statements rejected, and two verified proofs. Research-only simulated replay protection. Proof + two envelopes measured 282924 bytes versus current native transaction limit 149400. Input commitment is still public, hidden membership is missing, recipient anonymity and end-to-end quantum security are not established. Ciphertext consistency is not proven in the AIR. Full privacy, recovery, canonical resource bounds, native consensus, reorg, staking/mining/payout and independent security review remain required. No committed release date.

Genesis unchanged. Public PQ height 4657; staking 10000. No production ledger changes, real-fund transfers or changes to existing signing keys. No consensus size limit increased.
