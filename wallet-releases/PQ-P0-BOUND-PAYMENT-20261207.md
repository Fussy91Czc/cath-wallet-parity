# CATH private PQ — authenticated recipient envelope binding

7 December 2026. Research milestone only. No private mainnet activation or new wallet release.

## CZ
Soukromý důkaz nově váže přesné šifrované obálky pro příjemce a vratku. Jejich pozměnění, záměna či nahrazení jiným platným zašifrováním stejné mince způsobí odmítnutí původního důkazu. Prošlo 11 praktických kontrol a 26 zkoušek neplatného formátu. Nezávislá předběžná kontrola v C++ ověřila shodu výpočtu kontextu s Rustem a Pythonem: 5 kontrol a 30 odmítnutých neplatných rámců. C++ zatím neověřuje samotný STARK. Dvě rychlejší výpočetní konfigurace prošly ověřením, ale zvětšily důkazy; kompaktnější profil zůstává zachován.

## EN
The private proof now binds the exact encrypted recipient and change envelopes. Changing, swapping, or replacing them with a fresh valid encryption of the same note invalidates the existing proof. Eleven proof/admission checks and 26 structural rejection checks passed. Independent C++ outer-frame preflight matched the Rust and Python context digest, with five grouped checks and 30 invalid frames rejected. C++ does not yet verify the STARK. Two faster proving profiles verified successfully but increased proof size; the more compact profile is retained.

## DE
Der private Beweis bindet nun die exakten verschlüsselten Umschläge für Empfänger und Wechselgeld. Änderungen, Vertauschungen oder ein neues gültiges Verschlüsseln desselben Coins machen den vorhandenen Beweis ungültig. Elf praktische Prüfungen und 26 Prüfungen ungültiger Formate bestanden. Eine unabhängige C++-Vorprüfung stimmt mit dem Kontext-Hash in Rust und Python überein: fünf gruppierte Prüfungen und 30 abgelehnte ungültige Datensätze. C++ prüft den STARK selbst noch nicht. Zwei schnellere Profile wurden verifiziert, erzeugten jedoch größere Beweise; das kompaktere Profil bleibt erhalten.

## Technical record
- Research commit `d430bc466921fe85ea4830a969897d4b5fad16ba`, continuing `56164e200c535702c3895962533ff840bb907791`.
- CN2TXB01 research frame, SHA3-512 context, separate proof transcript domain. Original membership circuit unchanged; fixed 8/50/3/7 profile. First experimental parser run exposed an incorrect envelope marker; corrected to the actual nine-byte CATH-N2E version marker before the successful run.
- Actual proof 337,687 B, entire experimental frame 340,386 B. Current native effective weight limit 149,400 B unchanged; the actual frame is refused by the current-limit preflight before proof decoding. This is not a deployed native consensus guard.
- Faster profile 6/68/2/7: 420,269 B compact proof, 6.61 s, upstream classical bound 203 bits. Profile 7/58/2/7: 398,001 B, 13.65 s, bound 202 bits. Single-run measurements, not controlled device benchmarks or quantum security estimates. Existing profile preserves the smaller proof size.
- Binding authenticates bytes against third-party substitution; it does not prove that the creator encrypted an output honestly. Recipient anonymity, end-to-end PQ security and independent audit remain outstanding. New frame not yet integrated with the durable reference journal or native consensus. No production funds, balances, keys, genesis, staking schedule or production limit changed.
- Source bundle and verified research receipts archived on D:.
