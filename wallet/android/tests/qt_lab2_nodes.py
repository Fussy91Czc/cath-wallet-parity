"""Exercise the optional Qt recovery component against two native offline LAB2 nodes."""
import argparse
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile

GENESIS = "758834fc8690982b60f21cf3e75a9c55b50915cebcbf9b36b2e1adbf214cb0c1"


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("daemon", "native-root", "qa-root", "fixture"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--inside", type=Path, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.inside is None:
        with tempfile.TemporaryDirectory(prefix="cath-qt-ledger-") as workspace:
            subprocess.run(["unshare", "-Urn", sys.executable, "-B", __file__, *sys.argv[1:],
                            "--inside", workspace], env=dict(os.environ, HOME=workspace), check=True)
        return
    args.genesis = GENESIS
    for attr in ("daemon", "native_root", "qa_root", "fixture"):
        setattr(args, attr, getattr(args, attr).resolve(strict=True))
    subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
    interfaces = json.loads(subprocess.check_output(["ip", "-j", "addr"]))
    if [i["ifname"] for i in interfaces] != ["lo"] or subprocess.check_output(["ip", "route", "show", "default"]).strip():
        raise RuntimeError("Requires the disconnected loopback namespace")
    sys.path[:0] = [str(p) for p in (args.native_root / "tests/cath_pq_ledger_lab",
                                     args.native_root / "tests/cath_pq_lab2", args.qa_root / "qa",
                                     args.qa_root / "klienti", args.qa_root / "klienti/pool")]
    from create_spend import varint
    from two_nodes import Nodes, require
    from pq_payments import accept, funding, pool, reject, submit, verify_confirmation

    sender_secret, receiver_secret = [secrets.token_hex(32).encode("ascii") for _ in range(2)]
    backup = args.inside / "sender.p8"
    def qt(arguments, secret):
        return subprocess.check_output([args.fixture, *arguments], input=secret, timeout=30).decode("ascii").strip()
    sender, digest = qt(["create", backup], sender_secret).split()
    receiver, _ = qt(["create", args.inside / "receiver.p8"], receiver_secret).split()
    other, _ = qt(["create", args.inside / "other-receiver.p8"], secrets.token_hex(32).encode("ascii")).split()
    nodes = Nodes(args, args.inside)
    try:
        for role in ("a", "b"):
            require(nodes.start(role)["height"] == 1, "unexpected initial height")
        nodes.mine("a", {"pq_reward_commitment": sender})
        nodes.sync("a", "b")
        prev = funding(nodes, "a", sender)
        require(prev == funding(nodes, "b", sender) and prev[1:] == (0, 20_000_000_000), "incorrect subsidy")
        # This new process only receives the encrypted file, independent recovery pins and the recovery secret.
        fee, amount = 100_000_000, 19_900_000_000
        def signed_payment(recipient):
            witness = bytes.fromhex(qt(["witness", backup, sender, digest, prev[0], recipient], sender_secret))
            require(len(witness) == 1952 + 3309, "unexpected witness size")
            return (b"\x04\x00" + varint(fee) + b"\x01\x00" + bytes.fromhex(prev[0]) + varint(0) +
                    varint(len(witness)) + witness + b"\x01" + varint(amount) + b"\x01" + bytes.fromhex(recipient) +
                    b"\x00\x00").hex()
        wire = signed_payment(receiver)
        conflict = signed_payment(other)
        reject(nodes, "a", wire, "immature coinbase")
        while nodes.report_tip("a").height - 1 < 62:
            nodes.mine("a")
        nodes.sync("a", "b")
        txid = accept(nodes, "a", wire)
        height = nodes.mine("a")["height"]
        nodes.sync("a", "b")
        for role in ("a", "b"):
            verify_confirmation(nodes, role, txid, wire, receiver, amount, fee, height)
            submit(nodes, role, wire)
            require(txid not in pool(nodes, role), "replay reinserted a confirmed transaction")
            reject(nodes, role, conflict, "funding output already spent")
        report = {"genesis": GENESIS, "network": "private disconnected CATH LAB2",
                  "qt_recovered_owner": sender, "receiver": receiver, "funding_txid": prev[0],
                  "input_atomic": prev[2], "output_atomic": amount, "fee_atomic": fee,
                  "txid": txid, "confirmed_block": height, "block_hash": nodes.report_tip("a").block_hash,
                  "identical_transaction_bytes_on": ["a", "b"], "repeated_spend_rejected": True}
        print(json.dumps(report, sort_keys=True), flush=True)
    finally:
        nodes.finish()


if __name__ == "__main__":
    run()
