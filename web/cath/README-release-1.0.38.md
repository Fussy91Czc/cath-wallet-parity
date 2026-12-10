# CATH static landing pages: release 1.0.38

These three tracked files are byte-identical snapshots of the public Apache site verified on 10 December 2026, following the wallet catalog and description repair.

| Repository file | Production path | SHA-256 |
|---|---|---|
| `web/cath/index.html` | `/www/cath/index.html` | `7c56a8c80c9375e9a1d7170fc815891280c14d289bd90e589727b7597797f9fc` |
| `web/cath/en.html` | `/www/cath/en.html` | `1348ffe81f504c52686f1d136a04ad70d1c1056b20d6cded008efff4149082e0` |
| `web/cath/de.html` | `/www/cath/de.html` | `f3aea006d692c228b95d5b62818eb3b47885b427f969cc2cfe8d6c5202eaf330` |

The real site's DocumentRoot is **/www** (Apache 2). Do not use `/var/www/html` or `/www/lajkto`. The updater is a separate PHP document under `/www/cath/mainnet/index.php`; it was **not** replaced by this change.

If deploying these snapshots later, take fresh backups, compare the live preimage to the expected hash, replace files atomically, and verify all three public HTTPS pages and their six 1.0.38 download links. Do not remove historical 1.0.27 release files, overwrite actual wallet data, alter the chain, or restart the pool/validator services as part of static catalog maintenance.

This snapshot does not automatically deploy itself. The live pages were already published, verified over HTTPS, and saved with local backups. See [audit](../../wallet-releases/1.0.38/Desktop-and-site-parity-20261210.md) and [receipt](../../wallet-releases/1.0.38/site-publication-20261210.json).
