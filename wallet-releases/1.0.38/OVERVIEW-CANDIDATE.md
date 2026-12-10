# CATH Wallet 1.0.38 — compact overview candidate

Historical source-candidate record. For completed platform packaging, actual upgrades and public availability, see [release status](STATUS.md) and [final patchlog](PATCHLOG.md). The focused test results below describe the source-candidate stage before installer qualification. Based on the verified Android 1.0.37 shared source.

The overview shows the total, regular and protected balance, available regular amount when currently verified, a short pending-migration indicator and synchronization. A small shield describes verified PQ funds, not protection of the entire balance. All explanatory paragraphs and maintenance controls moved to Settings. The details button only navigates to Settings and cannot authorize migration or payments.

During refresh, the last coherent confirmed native/PQ pair may be displayed as historical. The cached values are presentation only, bound to wallet address, owner and verified local endpoint, and cleared on wallet/owner/node changes or lock. A new pair still requires strict native balance and matching canonical tip. No unverified balance is treated as zero; no JavaScript floating-point amount arithmetic. The cache is in memory only, not saved on disk.

## Focused QA
Qt 6.8.2, Debian 13 test environment on the desktop host. Tests use synthetic fixtures, no real wallet or funds.
- Existing and expanded status controller mock: 26 passed, zero failed/skipped (includes init/cleanup).
- Actual shared QML overview component: 14 passed, zero failed/skipped (12 combinations of CS/EN/DE and 260/300/330/900 px; includes init/cleanup). Checks include current/old pair, no mixing, unknown vs zero, exact eight-decimal values, layout fit and navigation signal.
- Translation catalogues regenerated for English and German.
- Initial layout test found wrapping/clipping on narrow widths; fixed with horizontal font fit and rechecked.
- Native signing, migration, genesis, consensus and production nodes unchanged. No production data was accessed. This is not a physical-device or installed-package qualification.
