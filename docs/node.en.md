# Run a CATH mainnet node

Use Ubuntu 24.04 x86_64 or compatible Linux and Python 3.11+. From the root of this kit, download the pinned node package and extract it. Run these commands as an ordinary user on your own host.

```sh
python3 release/fetch.py node --dest downloads
tar -xzf downloads/CATH-Node-1.0.0-rc1-linux-x86_64.tar.gz
./CATH-Node-1.0.0-rc1/cath-node --version
python3 node/node.py run
```

The binary reports `CATH Native 1.0.0 (mainnet)`. The default chain directory is `~/.local/share/cath-mainnet`. In a second terminal run the identity check, then start following an HTTPS peer. The helper validates complete rounds locally. Its synchronization report counts blocks including genesis. The `check` command reports zero-based chain height.

```sh
python3 node/node.py check
python3 node/node.py follow --node a
```

Verify genesis `699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb`, rules version 1 and staking height 10000. Compare the local tip hash with the [public peer](https://lajkto.eu/cath/mainnet/native-peer.php?node=a&action=tip). The daemon binds to loopback. Its offline flag delegates network transport to the HTTPS client. Stop each foreground process with Ctrl+C, then reuse the same chain directory to resume.

A pool requires a second independent ledger. Start the following in separate terminals. The last two processes exchange locally mined rounds in both directions. External peer followers may run alongside them.

```sh
python3 node/node.py run --data ~/.local/share/cath-mainnet-b --p2p 39473 --rpc 39474 --zmq 39475
python3 node/node.py follow --rpc 39474 --node b
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39471 --target-port 39474 --follow
python3 CATH-Node-1.0.0-rc1/klienti/cath_peer.py --network mainnet --source-port 39474 --target-port 39471 --follow
```

To let peers fetch your rounds, serve the two files in `node/https-peer/` using HTTPS and PHP with HTTP stream support (allow_url_fopen). Set endpoint environment variables `CATH_NETWORK=mainnet`, `CATH_NODE_A_PORT=39471` and `CATH_NODE_B_PORT=39474`. Exchange the URL ending in `native-peer.php` with another operator. Their follower uses `--peer YOUR_HTTPS_ENDPOINT`. Receiving official rounds is one-way. Verify that an external node imports a round you produced before advertising your pool. Keep native RPC on loopback.

## Signed updates at startup

For a replica with OpenSSL 3 on `PATH`, use `python3 node/node.py run --auto-update`. Keep your existing `--bundle`, `--data` and port arguments. The launcher reads the [CATH release manifest](https://lajkto.eu/cath/downloads/cath-node-updates-v1.json), verifies its signature and release serial, and checks compatible releases with a temporary database. After the mainnet RPC becomes healthy, it records the verified executable in the `.node-updates` subdirectory. The data directory stays the same across updates. A running replica checks for updates on its next start. An existing systemd service requires separate configuration.

The two-replica production service can use the [rolling updater](../node/two_node_updates.py) and [systemd timer](../node/systemd/). It checks the release signature, executable digest and a common confirmed block. The first replica must recover before the second restarts. A failed rollout restores the previous release and waits for a newer serial. Incompatible database changes require a separate deployment.
