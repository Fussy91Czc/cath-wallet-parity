# Catholic Coin
## Holy Trinity Protocol

Technical whitepaper · release draft · 28 November 2026

### 1. One chain, three kinds of work

Catholic Coin (CATH) is the native currency of the LajkTo project. One block history combines work from SHA-256d, Scrypt and RandomX miners. Its smallest accounting unit is 0.00000001 CATH. The protocol’s biblical names also appear in the project’s literary work, Biblia Catholica.

A full round contains three ordered blocks, Father (SHA-256d), Son (Scrypt) and Holy Spirit (RandomX). A round targets approximately 180 seconds. The node issues templates that bind each lane’s work to the common parent, target and payout output. It independently verifies the cryptographic proof before committing the ordered blocks.

Consensus also permits two valid lanes after a 180-second timeout from the previous close, subject to the chain’s timestamp rules. The reference pool requests full rounds. Difficulty adjusts separately for each algorithm. Each adjustment needs at least four consecutive interval samples and retains up to eight. When at least six samples are available the node discards the shortest and longest.

### 2. Chain verification and the calendar

Each replica fetches closed rounds from an HTTPS peer, verifies them locally and maintains its own ledger. The consensus rules version is 1. The synchronizer prefers the branch with greater cumulative work and uses the lower tip hash to break a tie. The two official replicas use separate databases on one VPS. Independent operators can host additional replicas and arrange reciprocal peering.

The holiday schedule takes the parent chain’s median time in UTC. Difficulty drops by 18% on 6 January, by 25% on Easter Sunday, and by 30% on both All Souls’ Day (2 November) and 25 December. All three algorithms receive the same reduction.

### 3. Issuance and staking

Genesis assigns 150,000,000 CATH to a founder output unlocking at height 60. The initial base mining reward is 200 CATH per block. The first halving is at height 2,125,001, with subsequent halvings every 2,125,000 blocks. Integer rounding and a final adjustment bring the original mining schedule to 850,000,000 CATH. A perpetual subsidy of 7.5 CATH per block starts at height 74,375,002, so supply continues growing.

Staking activates at height 10,000 inclusive. The protocol accounts separately for a staking reward reserve of 2,000,000,000 CATH. Payments from the reserve enter circulation as rewards are claimed. A separate network exercised a signed deposit, early and mature withdrawals, and a branch rollback. Chain time determined the test lock period.

### 4. Fallen angels, mana and karma

The Heavenly Gate ties eligibility for mana to RandomX difficulty. The threshold is 5,000,000,000 from height 144 with 11 samples. A wallet signs a one-time pool challenge. The node checks the submitted work against its template, parent, target and miner address. Each verified receipt can earn a reward once. A chain reorganization recalculates the affected outputs.

Up to 1,000,000 CATH becomes available over each 36-month cycle. The allowance accrues over time, unused credit carries forward within the cycle, and any remainder expires at the end. The working rate is 0.00000050 CATH per 130,000 units of expected work. Karma evaluates up to 100 attempts starting at 20 recorded attempts. A valid-work ratio at or below 40% pauses mana and recovery to 50% restores eligibility. Aura covers seven UTC days. The two-pool test used shared records. Independent karma exchange and live wallet delivery of pending receipts are still in development.

### 5. Pool mining, SOLO and payouts

In shared mode the pool takes 1% of a block reward. Miners share the remainder in proportion to accepted work on that algorithm in the same round. For a SOLO winner the finder receives 98% of the reward for that block and the commission is 2%. Two nodes verify the accepted blocks and the settlement worker checks wallet ownership of the mining outputs.

Commission is settled to the published founder fee address once the final block of a round reaches 60 confirmations. The operator covers transaction fees from commission. Net miner credits accumulate by address across algorithms, modes and rounds. An address receives its full net balance once it reaches 20 CATH. The pool’s signed payout address is dedicated to settlement. The genesis allocation has a separate address and unlock condition.

### 6. Verification and open work

The public testnet crossed heights 63, 64 and 65 and confirmed miner payouts. In a separate difficulty test a second node verified 90 rounds and 270 blocks. Another isolated network carried 19.99999999 CATH into the next round, then paid exactly 20 CATH after one more atomic unit accrued. All three official mainnet ports served jobs in both modes. On 28 November 2026 both official nodes reported height 0. The first mined mainnet round and mature mainnet payout are pending.

Wallet owners retain their keys. The founder’s physical phone received 1.25 testnet CATH in block 147. A two-way payment involving that phone still needs evidence. The project plans to donate 50% of voluntary service income after any applicable VAT. Recipient consent and actual transfers will be documented separately.

## Identity and verification

Mainnet genesis `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`.

[Node source code](https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip) · [Payout address proof](https://lajkto.eu/cath/mainnet/pool-payout-owner.json) · [Mainnet status](https://lajkto.eu/cath/mainnet/)
