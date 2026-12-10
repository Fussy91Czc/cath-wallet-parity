# CATH Wallet 1.0.37: whole-plan PQ migration — development record

## Release outcome — 10 December 2026

The exact source candidate `15ebd0f2cc4e15848db4ed60a166a5db1e70b67c` completed native linking, isolated funded migration, ARM64 packaging, publisher signing and a .36-to-.37 Android upgrade qualification. Android 1.0.37 is publicly available on the official LAJKTO download/update channel. The [final release notes](Android-1.0.37-Release-Notes.md) and [release evidence](wallet-releases/1.0.37/STATUS.md) supersede the open gates recorded below. This release does not claim that Windows or Linux 1.0.37 packages are available. Physical-device rendering and the complete in-app HTTP download flow were not retested.

## Historical development-stage assessment

The 16-input cap is a consensus rule, not merely a wallet setting. It remains unchanged. This branch implements a local wallet-only incremental plan-preparation RPC with disjoint key images, and a Qt controller that verifies each exact signed transaction. The new form displays the number of prepared transactions, exact total principal, actual total fees, debit, destination and unallocated remainder. Individual reviewed transactions can be expanded. One explicit approval signs a consent for the exact plan; subsequent sends use only the already reviewed wire, each protected by the existing journal and its per-transaction consent. The next transaction is sent only after canonical confirmation of the earlier ones.

Further automation stops at cancellation, app background/lock, identity change, missing transaction, unknown send result or unsafe input. Restart does not resume a plan. The manual history check never sends. A moving tip may retry only the read-only history observation, not an uncertain relay.

Development defaults: aggregate fee cap 5 CATH (not a charge), at most 64 transactions / 1024 inputs / 8 MiB of signed wire in a review. Unallocated funds are disclosed and are never silently authorized. These are candidate UI/resource bounds, not changes to consensus or user balances.

## QA completed at the development stage

- Migration-controller Qt mock: 42 passed, 0 failed, including existing migrated wallet with historical proof, single approval, exact ordering, cancellation, lock, unavailable inputs and missing transaction.
- Existing journal: 13 passed, 0 failed, 1 skipped (dedicated ENOSPC filesystem not supplied).
- Production QML harness: CS, EN, DE at 360 and 390 logical pixels passed, with regenerated translations.
- Native patch applies cleanly to the exact five production-era source files. Both altered C++ translation units passed the original Linux production compiler flags with -fsyntax-only.
- No production wallet, keys, real funds, node binary or update channel was modified.

## Historical release gates (now completed for Android)

1. Build and link the native wallet RPC with the patch in a clean isolated source/build tree, preserving mainnet genesis and consensus flags.
2. Execute an isolated funded-chain test with more than 16 distinct inputs, real signing, independent inspection, exact fee totals, serial confirmation, cancellation/restart and rejection of spent inputs. Exercise a reopened previously migrated wallet.
3. Rebuild the ARM64 wallet RPC and Qt APK with the original publisher signing key. Validate source-to-artifact identity and a real upgrade from the exact published 1.0.36. Verify physical-device rendering/startup if possible.
4. Only after these gates pass, publish 1.0.37 and promote its official update feed. Existing public 1.0.36 remains unchanged.

See qa/native/cath-pq-plan-step-137.patch and wallet-releases/1.0.37/development-qa.json.
