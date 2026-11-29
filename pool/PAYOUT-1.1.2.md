# CATH pool payments 1.1.2

Pool operators can run this kit with their existing CATH mainnet nodes, operator configuration, ledger and payout wallet.
The payout worker waits for the same transaction in the same block on both configured replicas before signing the next round. It checks input key images on both nodes before recording or broadcasting new signed bytes. Validation and signing release the share ledger write lock. Retries reuse the recorded transaction.

Run `python3 pool/engine/qa/minimum.py` and `python3 pool/engine/qa/payout_inputs.py` from the root of the operator kit. The tests cover a restart during relay, independent node confirmation, repeated inputs, several queued rounds, the 20 CATH threshold, multi-transaction payouts and concurrent share recording.

The LAJKTO mainnet nodes confirmed the replacement for round ending at height 15 in block 468. Its transaction ID is `ceaa65968714d940b0f071584641c89490ad458cc5a00973f8d181c3d295f9ed`. The following rounds paid automatically in blocks 477, 483 and 489. The public dashboard shows current wallet-specific payments and the mature queue.

[Mainnet pool](https://lajkto.eu/pool/cath.php?lang=en) · [Block 468](https://lajkto.eu/pool/cath-explorer.php?lang=en&view=mainnet&q=468)
