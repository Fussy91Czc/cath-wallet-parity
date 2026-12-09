# CATH Wallet 1.0.28 / PQ recovery interaction

PQ-2026-12-07-03. Reported on real Android 1.0.27: selected backup, blank recovery-code field, pending verification and repeated wizard. Public amount preference was selected. Screenshot does not establish whether the correct code was entered or which file was selected.

Fix a confirmed source defect: retain the current nonsecret file selection and verification stage when the same open wallet is temporarily locked while the user retrieves their recovery code. Clear entered code on lock; do not authorize any signing while locked. Real close or wallet switch revokes proof and clears the wizard. Continue existing confirmed backup recovery directly. Provide explicit Paste recovery code, checksum validation, file-read, format, identity mismatch and authentication messages (CS/EN/DE). Permit copied whitespace without weakening the original authenticated envelope. Never register a different owner over an existing pending/confirmed identity. Existing files, keys and balances unchanged.

Initial real QML and cryptographic recovery tests passed. Android-specific file picker and install verification required before publishing. Private PQ remains unsupported; no native, genesis, staking or consensus change. Public PQ height 4657; staking height 10000.
