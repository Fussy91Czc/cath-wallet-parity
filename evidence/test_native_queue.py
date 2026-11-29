"""A native signer may choose an input from a previous transaction until it confirms."""
from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

POOL = Path(__file__).resolve().parents[1] / "pool" / "engine" / "klienti" / "pool"
sys.path.insert(0, str(POOL))
sys.path.insert(0, str(POOL.parent))

import accounting


class CommissionFixture:
    recipient = "founder"

    def distribute(self, book, anchor, details, allocate):
        rows = [(anchor, lane, "shared", 100, 20000000000, 200000000, self.recipient)
                for lane in accounting.ALGORITHMS]
        return {"miner": 59400000000, self.recipient: 600000000}, rows


class NativeQueueTest(unittest.TestCase):
    def test_confirmation_precedes_next_signature_including_restart(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "pool.sqlite3"
            book = accounting.Accounting(path)
            fees = CommissionFixture()
            states = {}
            signed = []

            def rpc(port, method, params=None):
                if method == "get_info":
                    return {"height": 201}
                h = params["height"]
                return {"block_header": {"hash": "block-" + str(h)}}

            def prepare(wallet, amounts, recipient, commission):
                self.assertEqual(amounts, {"miner": 59400000000, "founder": 600000000})
                tx = "tx-" + str(len(signed) + 1)
                signed.append(tx)
                states[tx] = "pending"
                return {"tx": tx}

            def inspect(book, anchor, wallet, payment):
                return states[payment["tx"]] == "confirmed"

            def tick():
                return accounting.settle(book, 12345, None, commission=fees, local_wallet=True)

            with patch.object(accounting, "rpc", rpc), patch.object(accounting, "prepare_payout", prepare), patch.object(accounting, "settle_native", inspect):
                for h in (3, 6, 9):
                    book.db.execute("INSERT INTO rounds VALUES (?,?,?,?,?,?)",
                                    ("round-" + str(h), h, "block-" + str(h), "{}", "confirmed", None))
                self.assertEqual(tick(), [(3, "broadcast")])
                book.db.close()
                book = accounting.Accounting(path)
                self.assertEqual(tick(), [(3, "broadcast")])
                self.assertEqual(signed, ["tx-1"])
                states["tx-1"] = "confirmed"
                self.assertEqual(tick(), [(3, "paid")])
                self.assertEqual(tick(), [(6, "broadcast")])
                self.assertEqual(signed, ["tx-1", "tx-2"])
                self.assertEqual(book.db.execute("SELECT count(*) FROM commission_charges").fetchone()[0], 6)
                # Older databases may already have a journalled payment later in height order.
                book.db.execute("UPDATE rounds SET state='paid' WHERE height=6")
                book.db.execute("UPDATE rounds SET state='confirmed' WHERE height=3")
                book.db.execute("UPDATE rounds SET state='signed',txs=? WHERE height=9", (json.dumps({"tx":"tx-2"}),))
                self.assertEqual(tick(), [(9, "broadcast")])
                self.assertEqual(signed, ["tx-1", "tx-2"])
            book.db.close()

if __name__ == "__main__":
    unittest.main()
