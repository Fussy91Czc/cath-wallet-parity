# Independent pool operator

## Mining Hotfix 1.1.3 and tool versions

[Mining Hotfix 1.1.3](MINING-HOTFIX-1.1.3.md) updates Stratum in an existing kit; it does not replace the payout implementation. Check the original file hashes as described in its guide before applying it.

For a fresh installation this installer uses the existing **1.1.0** node release. The signer and RandomX still build from the separately pinned `CATH-1.0.0-rc1-source.zip`: the wallet CLI must report `CATH Native 1.0.0 (mainnet)` and the node must report `CATH Native 1.1.0 (mainnet)`. The older signer source does not replace the node. The Linux node archive includes runtime libraries and requires glibc 2.38 or newer; Ubuntu 24.04 x86_64 remains the recommended target.

If `pool/operator.local.json` exists, the installer preserves it and returns immediately. It therefore does not update an existing node path or service. The hotfix preserves runtime data, payout configuration and the ledger. For an existing installation, verify that both replicas already run node 1.1.0 before using the new bundle path.

### Payout policy

The portable kit retains its **20 CATH** minimum and per-round settlement without an hourly scheduler. The official LAJKTO pool separately runs a **100 CATH = 10000000000 atoms** minimum, new batches every **3600 seconds**, retries of original pending transactions every **20 seconds**, and catch-up batches of at most **32 rounds**. Both require **60 confirmations on both replicas**. This mining hotfix does not backport that separate hourly payout policy into the portable kit.

## Quick install on Ubuntu 24.04 x86_64

Install the build dependencies from the root of the extracted kit. Run the second command as the operator. It verifies the source and node downloads, builds the local signer and RandomX, and creates the initial configuration. Repeating it preserves existing settings.

```sh
sudo apt-get install python3 ca-certificates unzip build-essential cmake ninja-build git pkg-config libboost-system-dev libboost-filesystem-dev libboost-thread-dev libboost-chrono-dev libboost-regex-dev libboost-serialization-dev libboost-program-options-dev libboost-date-time-dev libboost-locale-dev libssl-dev libsodium-dev libzmq3-dev libunbound-dev libusb-1.0-0-dev libhidapi-dev libreadline-dev libunwind-dev libexpat1-dev nettle-dev
python3 scripts/install-operator.py
```

Run both nodes in separate terminals. For the two node commands and the reciprocal followers in the node guide, use the bundle path below. Then provision the operator wallet and start Stratum and payouts.

```sh
BUNDLE=operator-tools-node-1.1.0/CATH-Node-1.1.0
python3 node/node.py run --bundle "$BUNDLE"
```

[API, RPC & Stratum (EN)](../docs/pool-integration.en.md)

Start two CATH mainnet ledgers, run the local reciprocal followers and arrange an external peer that will fetch your rounds. The [node guide](../docs/node.en.md) gives the commands. Use your own persistent Linux host, Python 3.11+, libsodium and libnettle. Our reference fee policy pays 1% for shared blocks and 2% for SOLO blocks to the published CATH founder fee address. The operator’s dedicated payout wallet is created on the operator’s own server.

Build the `simplewallet` CMake target from the pinned `core-source` archive with `CATH_NETWORK=mainnet`. The executable is named `build/bin/lajkto-wallet-cli`. Copy it to `build/bin/cath-wallet-cli` and verify its version and digest. Build the `randomx` target with `BUILD_SHARED_LIBS=ON`. The [complete build commands](README.md) work in every language. Copy `pool/operator.example.json` to `pool/operator.local.json`. Set the reviewed CLI digest, library paths, local node ports and public statistics file. Paths are relative to the configuration file.

```sh
python3 pool/cath_pool.py provision --config pool/operator.local.json
python3 pool/cath_pool.py check --config pool/operator.local.json
python3 pool/cath_pool.py serve --config pool/operator.local.json
```

In a separate terminal on the same server run `python3 pool/cath_pool.py payouts --config pool/operator.local.json`. Provisioning can be repeated. The signature binds the wallet, fee recipient and both rates to the mainnet genesis. Store and back up the private runtime directory and ledger together. Expose only the statistics, public ownership proof and static website. Set your own host, feed, peer and proof URL in `web/pool-config.json`. Change the loopback bind to your intended interface after verifying reciprocal propagation.

Use port 43433 for SHA-256d, 43434 for Scrypt and 43435 for RandomX (XMRig rx/0). Log in with a CATH mainnet address and optional worker suffix. Password `x` selects shared work and `solo` selects SOLO. The operator covers transaction fees out of commission. Miner credit carries over across modes, algorithms and rounds until the net total is at least 20 CATH. Settlement begins at 60 confirmations of a round’s last block.
