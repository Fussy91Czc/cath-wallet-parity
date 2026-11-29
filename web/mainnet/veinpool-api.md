# CATH mainnet statistics API

`GET https://lajkto.eu/cath/mainnet/cath-stats.php` returns a compact JSON object. No credentials are required. Add `?algo=randomx` for RandomX alone. The other algorithm IDs are `sha256d` and `scrypt`.

- `network.height` is the last confirmed mainnet block height and `network.block_time` is its Unix timestamp. `genesis` identifies the CATH chain. `network.observed_at` is the collection time in UTC.
- `algorithms.<id>.difficulty` is the expected number of hashes for that algorithm's mining target. `network_hashrate` is null because confirmed rounds do not record how long each algorithm was actively hashing. `confirmed_work_per_second` is confirmed work divided by full round time over 15 minutes, including lane wait time. `target` is the next round's 256-bit target in hexadecimal.
- `algorithms.<id>.pool_hashrate` is observed H/s at the official CATH pool. The same object includes `pool_miners`, `pool_blocks` and `stratum`. Pool and network statistics are separate. Compare hashrates within one algorithm.
- `pool.modes` lists the login passwords for shared and SOLO mining and their fees. Use a public CATH mainnet payout address for Stratum.
- A stale source has `status: "unavailable"` and null values. If neither source is fresh, the endpoint returns HTTP 503. Successful responses can be cached for 30 seconds.

This endpoint serves statistics for integrations such as VeinPool. Independent mining and block production still require a CATH node that follows all three Holy Trinity Protocol lanes.
