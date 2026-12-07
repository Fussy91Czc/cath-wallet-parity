# CATH private PQ — C++ proof verification and authenticated durable journal

7 December 2026. Research milestone only; no mainnet activation or wallet release.

## CZ
Nativní rozhraní v C++ nyní volá skutečný kryptografický ověřovač v Rustu. Prošlo všech 27 kontrol, včetně pozměněných důkazů, veřejných údajů, zašifrovaných obálek a neplatných délek. Nový trvalý žurnál CN2LOGB1 ukládá přesný rámec CN2TXB01 a při opětovném otevření ověřuje důkaz s kontextem zašifrovaných obálek. Prošlo 18 kontrol obnovy a utrácení a 24 kontrol žurnálu, včetně čtyř skutečných ukončení testovacího procesu. Původní žurnál CN2LOG01 navíc prošel všemi 37 regresními kontrolami. Celkem 106 kontrol, z toho 69 v novém propojení a scénáři. Soukromé převody zatím nejsou na hlavní síti aktivní.

## EN
The native C++ interface now calls the actual Rust cryptographic verifier. All 27 checks passed, including altered proofs, public fields, encrypted envelopes and invalid lengths. New CN2LOGB1 durable records preserve the exact CN2TXB01 frame and verify the envelope-bound transcript on replay. Eighteen recovery/spend and 24 journal checks passed, including four actual process kills. The original CN2LOG01 journal passed all 37 regression checks. Total 106 checks, including 69 for the new bridge/bound scenario. Private mainnet payments remain inactive.

## DE
Die native C++-Schnittstelle ruft jetzt den tatsächlichen kryptografischen Rust-Verifizierer auf. Alle 27 Prüfungen bestanden, einschließlich veränderter Beweise, öffentlicher Felder, verschlüsselter Umschläge und ungültiger Längen. Das neue dauerhafte Journal CN2LOGB1 speichert den exakten CN2TXB01-Rahmen und prüft beim Wiederöffnen den an die Umschläge gebundenen Beweis. 18 Wiederherstellungs-/Ausgabeprüfungen und 24 Journalprüfungen bestanden, einschließlich vier tatsächlicher Prozessabbrüche. Das bisherige Journal CN2LOG01 bestand alle 37 Regressionstests. Insgesamt 106 Prüfungen, davon 69 für die neue Schnittstelle und das neue Szenario. Private Mainnet-Zahlungen sind noch nicht aktiv.

## Verification and release gates
- Research commit `8dc0d3869ae6dd86de5ae9fc974d5fa8c6e07eec`, continuing `d430bc466921fe85ea4830a969897d4b5fad16ba`. Static library SHA-256 `9694f323f4e021436c5256a1264386d457953da258145e11cbe40f076576d8bd`; dependency p3 pinned at `0d803737b681774186cd283b1fd2d8e493655c82`.
- C++ UBSan harness passes after final rebuild; Rust C ABI catches unwinding and enforces input bounds but is not a complete hostile-input or resource-exhaustion audit.
- Bound journal rejects altered/swapped ciphertext even with a recomputed record checksum, refuses legacy record domains and different proof profiles. Old format remains separate. Two actual bound proofs and two legacy regression proofs; eight actual process-crash tests across both runs. Power-loss durability was not tested. Trusted external checkpoint required against malicious removal of history.
- Actual previously generated bound frame: 340,386 B. New compact proofs: 338,967 and 340,887 B before 2,699 B framing. Current effective native limit remains 149,400 B. Current-budget preflight refuses the oversized frame.
- Initial combined build exposed native dependency linkage errors, fixed by using the rlib and a shared compiled engine for the CLI and C ABI. Final offline build of all research binaries and library passed.
- The verifier is not yet linked into cathd consensus. Canonical native block/undo state, conversion/issuance and multi-input accounting, proof resource budget, independent cryptographic/privacy review, and cross-platform wallet implementation remain release gates. Binding ciphertext bytes does not prove honest encryption in the AIR.
- Source bundle, library, synthetic public proof and receipts backed up on D:. No production assets, balances, keys, genesis, public PQ activation height 4657 or staking height 10000 changed. Development wallet 1.0.29 remains unreleased.
