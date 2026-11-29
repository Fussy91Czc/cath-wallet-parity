# Independent pool operator

Start two CATH mainnet ledgers, run the local reciprocal followers and arrange an external peer that will fetch your rounds. The [node guide](../docs/node.en.md) gives the commands. Use your own persistent Linux host, Python 3.11+, libsodium and libnettle. Our reference fee policy pays 1% for shared blocks and 2% for SOLO blocks to the published CATH founder fee address. The operator’s dedicated payout wallet is created on the operator’s own server.

Build the `simplewallet` CMake target from the pinned `core-source` archive with `CATH_NETWORK=mainnet`. The executable is named `build/bin/lajkto-wallet-cli`. Copy it to `build/bin/cath-wallet-cli` and verify its version and digest. Build the `randomx` target with `BUILD_SHARED_LIBS=ON`. The [complete build commands](README.md) work in every language. Copy `pool/operator.example.json` to `pool/operator.local.json`. Set the reviewed CLI digest, library paths, local node ports and public statistics file. Paths are relative to the configuration file.

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py serve --config pool/operator.local.json
```

In a separate terminal on the same server run `python3 pool/cath_pool.py payouts --config pool/operator.local.json`. Provisioning can be repeated. The signature binds the wallet, fee recipient and both rates to the mainnet genesis. Store and back up the private runtime directory and ledger together. Expose only the statistics, public ownership proof and static website. Set your own host, feed, peer and proof URL in `web/pool-config.json`. Change the loopback bind to your intended interface after verifying reciprocal propagation.

Use port 43433 for SHA-256d, 43434 for Scrypt and 43435 for RandomX (XMRig rx/0). Log in with a CATH mainnet address and optional worker suffix. Password `x` selects shared work and `solo` selects SOLO. The operator covers transaction fees out of commission. Miner credit carries over across modes, algorithms and rounds until the net total is at least 20 CATH. Settlement begins at 60 confirmations of a round’s last block.
