# PQ balance snapshot regression

This target compiles the production `pqstatusbadge.cpp` unchanged. The native
wallet, local daemon transport and PQ scanner result are asynchronous fixtures;
the scanner's block/transaction verification remains covered by the separate
`test_pqmigrationscan.cpp` tests.

The displayed total must combine two confirmed-chain balances under one pinned
tip. The controller first obtains a verified PQ scan, requests an ordinary
native wallet refresh, reads `get_balance` with `strict: true`, then rechecks the
policy, height and exact tip hash. Native strict accounting excludes pending
incoming/change and retains confirmed inputs whose spend is only pending. This
prevents a pending PQ-to-native transfer from being counted on both sides.
The normal native balance and available-to-send displays keep their existing
accounting. A combined balance is informational and authorizes no transaction.

The cases cover exact atomic units beyond JavaScript's integer range, overflow,
zero versus unknown, pending receipt double counting, the native refresh/final
tip boundary, same-height reorganization, policy/identity/height changes,
delayed callbacks, expiry and deferral while the native wallet is busy. Previous
PQ amounts may be retained only as explicitly labelled historical information.

Run with Qt 6.5 or later:

```sh
cmake -S wallet/android/tests/pq_status_badge_mock -B build/pq-status-badge
cmake --build build/pq-status-badge
ctest --test-dir build/pq-status-badge --output-on-failure
```
