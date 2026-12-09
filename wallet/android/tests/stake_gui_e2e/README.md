# CATH LAB3: guarded post-quantum staking wallet

This is an isolated Linux test profile, not a production wallet or a mainnet fork.
Enable CATH_WALLET_PQ_MIGRATION_LAB and CATH_WALLET_PQ_STAKE_LAB in the
desktop Linux build. The latter is forbidden on other platforms and mainnet.
Use the matched native locked-staking lab (commit 8c7f34c7581ae877418ccec6c8125fb338195741)
and its v7/v8 stake protocol. Do not mix with production wallets or real funds.

The controller verifies the active canonical local chain, owned stake terms,
independent mature PQ fee source, amount disclosure consent, fee bounds and
encrypted backup. The native wallet supplies the v7 classical countersignature;
the Qt adapter verifies the PQ signature and unchanged reviewed bytes. Native
consensus verifies the complete signature set. V8 claims pay principal and
eligible reward directly to the bound PQ owner. Early withdrawal forfeits reward.

Signed bytes are durably persisted before relay. Restart recovery requires
explicit same-wire retry and still-valid consent. A stale record following a
reorganization or maturity change is not automatically re-signed.
The journal implementation is Linux-only.

QA: six CTest suites pass, including 39 stake adapter/journal assertions.
The isolated two-node GUI lifecycle exercises 65 checks, including encrypted
backup creation and verification, refusal of private choice and insufficient fee,
wrong recovery code, cancel, crash after save before network transmission,
same-wire restart, confirmation, early claim review, mature payout and balance
scan. The independent fee input is funded through the prior tested native v5
migration. The public receipt contains no wallet recovery secret. It records
test amounts and canonical transaction identifiers only.

This does not complete private amount proofs, mainnet activation, Windows or
Android integration, or production update signing.
