# CATH private PQ — durable reference journal

7 December 2026. Research milestone only; not a new wallet release or mainnet activation.

## CZ
Referenční soukromá účetní kniha nyní ukládá transakční důkazy a šifrované údaje o příjmu do trvalého žurnálu. Po opětovném otevření ověří každý uložený důkaz, posloupnost záznamů, jedinečnost nullifierů a výsledný kořen stromu. Zkouška zahrnovala čtyři skutečná násilná ukončení testovacího procesu před a po dokončení zápisu a návratu účetnictví. Prošlo 19 nových kontrol trvalého žurnálu a 18 kontrol obnovy a utrácení, celkem 37 kontrol. Ověřeny dva skutečné kryptografické důkazy. Soukromá varianta ještě není aktivní; jde o referenční výzkumný žurnál, nikoli produkční databázi blockchainu.

## EN
The private-PQ reference ledger now persists proofs and encrypted receipt envelopes in a durable journal. Reopening verifies the proof, record chain, nullifier uniqueness and resulting commitment root. Four actual SIGKILL tests exercised apply/undo before rename and after directory sync. Nineteen new journal checks and eighteen recovery/spend checks passed, 37 in total; two actual cryptographic proofs verified. This is a research reference journal, not production blockchain storage or a private-PQ activation.

## DE
Die private PQ-Referenzbuchhaltung speichert Beweise und verschlüsselte Empfangsdaten in einem dauerhaften Journal. Beim erneuten Öffnen werden Beweise, Datensatzkette, Nullifier-Eindeutigkeit und Commitment-Wurzel geprüft. Vier tatsächliche Prozessabbrüche prüften Einfügen und Rückgängigmachen vor und nach dem dauerhaften Eintrag. 19 neue Journalprüfungen und 18 Wiederherstellungs-/Ausgabeprüfungen bestanden, insgesamt 37. Zwei kryptografische Beweise verifiziert. Forschungsjournal, keine Produktionsdatenbank oder Mainnet-Aktivierung.

## Technical record
- Source commit: `56164e200c535702c3895962533ff840bb907791`, continuing `678ec76303e2ee1a7858df3262299e20d9df0a5e`.
- Exclusive writer lock; staged file, file sync, rename and directory sync; bounded records with chained SHA3-512 digests; proof validation on replay and exact apply/undo state reconstruction.
- Corrupt/truncated records, missing interior record, wrong initial commitment set, invalid proof with recomputed checksum and incorrect post-state root rejected. Ambiguous IO errors require reopening and replay.
- Six committed records, four active encrypted envelopes, 1,359,346 journal bytes. Two measured compact proofs: 338,327 and 335,447 bytes before envelopes and framing. Both exceed the 149,400-byte effective native transaction weight limit.
- Test uses isolated Linux processes and synthetic funds. Actual power-loss durability was not tested. A trusted external checkpoint is required to detect malicious journal-tail deletion. The current bounded file journal clones and replays reference state; production scalability, hostile-input decoder and filesystem hardening, native consensus integration, full privacy and independent audit remain outstanding.
- Source bundle and verified receipt archived on D:. No mainnet keys, existing balances, consensus limits, genesis, public PQ activation height 4657, or staking height 10000 changed. Development wallet 1.0.29 remains unreleased.
