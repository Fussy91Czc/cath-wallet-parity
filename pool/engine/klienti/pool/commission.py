"""CATH pool operator fees, calculated once per winning block in atomic units."""
from collections import defaultdict
from dataclasses import dataclass
import json
import re

SHARED_BPS = 100
SOLO_BPS = 200
MAIN_RECIPIENT = "C46Lpc1JLGgizomj3pQxaKjB7yUL2j3fKTZMmBME5m4uHAr9Mteo4ca8jNoxSwx8p9MsygNY5yfnhfBnuEGvJmfyBZU5444"


@dataclass(frozen=True)
class Commission:
    recipient: str
    genesis: str

    @classmethod
    def from_file(cls, path, network):
        data = json.loads(path.read_text())
        expected = {"format", "genesis", "recipient", "shared_bps", "solo_bps"}
        if (set(data) != expected or data["format"] != "CATH-POOL-COMMISSION-1"
                or data["genesis"] != network.genesis
                or type(data["shared_bps"]) is not int or data["shared_bps"] != SHARED_BPS
                or type(data["solo_bps"]) is not int or data["solo_bps"] != SOLO_BPS
                or not isinstance(data["recipient"], str)
                or not re.fullmatch(r"[1-9A-HJ-NP-Za-km-z]{95}", data["recipient"])):
            raise ValueError("Invalid pool commission policy")
        if network.name == "mainnet" and data["recipient"] != MAIN_RECIPIENT:
            raise ValueError("Unexpected mainnet commission address")
        return cls(data["recipient"], network.genesis)

    def distribute(self, book, anchor, details, allocate):
        combined = defaultdict(int)
        charges = []
        for lane, block in details.items():
            winner = book.db.execute("""
                SELECT s.address, m.id IS NOT NULL
                FROM winning_shares w
                JOIN shares s ON s.id=w.share_id AND s.anchor=w.anchor AND s.lane=w.lane
                LEFT JOIN solo_shares m ON m.id=s.id
                WHERE w.anchor=? AND w.lane=?""", (anchor, lane)).fetchone()
            if winner is None and book.db.execute("""
                SELECT 1 FROM solo_shares m JOIN shares s ON s.id=m.id
                WHERE s.anchor=? AND s.lane=? LIMIT 1""", (anchor, lane)).fetchone():
                raise ValueError("Missing owner of winning share")
            solo = bool(winner and winner[1])
            rate = SOLO_BPS if solo else SHARED_BPS
            gross = block["reward"]
            fee = gross * rate // 10000
            if solo:
                recipients = {winner[0]: gross - fee}
            else:
                rows = book.db.execute("""
                    SELECT s.address,s.units FROM shares s LEFT JOIN solo_shares m ON m.id=s.id
                    WHERE s.anchor=? AND s.lane=? AND m.id IS NULL""", (anchor, lane))
                weights = defaultdict(int)
                for address, units in rows:
                    weights[address] += int(units)
                recipients = allocate(gross - fee, weights)
            for addr, amount in recipients.items():
                combined[addr] += amount
            combined[self.recipient] += fee
            charges.append((anchor, lane, "solo" if solo else "shared", rate,
                            gross, fee, self.recipient))
        return {a: v for a, v in sorted(combined.items()) if v}, charges
