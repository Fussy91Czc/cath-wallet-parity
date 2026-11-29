"""Persistent local development chain and exchange of validated rounds."""
from dataclasses import asdict
import json
from pathlib import Path
import sqlite3

from htp import LANE_ORDER, Candidate, Confirmed, InvalidRound, RoundModel, Tip, prefer
from payments import InvalidPayment, PaymentBlock, decode_payment

MAX_BUNDLE_BYTES = 512 * 1024
MAX_INPUTS = 128
MAX_INPUT_CHARS = 256


def encode(candidates: tuple[Candidate, ...]) -> str:
    ordered = sorted(candidates, key=lambda item: LANE_ORDER[item.algorithm])
    rows = [asdict(candidate) for candidate in ordered]
    for row in rows:
        if row["payment"] is None:
            del row["payment"]
    result = json.dumps(rows, separators=(",", ":"))
    if len(result) > MAX_BUNDLE_BYTES:
        raise InvalidRound("canonical round envelope is too large")
    return result


def unique_fields(fields: list[tuple[str, object]]) -> dict:
    values = dict(fields)
    if len(values) != len(fields):
        raise InvalidRound("duplicate JSON field")
    return values


def decode(bundle: str) -> tuple[Candidate, ...]:
    if not isinstance(bundle, str) or len(bundle) > MAX_BUNDLE_BYTES:
        raise InvalidRound("invalid round envelope size")
    try:
        if len(bundle.encode("utf-8")) > MAX_BUNDLE_BYTES:
            raise InvalidRound("invalid round envelope size")
        rows = json.loads(bundle, object_pairs_hook=unique_fields)
    except InvalidRound:
        raise
    except (ValueError, RecursionError) as error:
        raise InvalidRound("invalid round JSON") from error
    if type(rows) is not list or len(rows) not in (2, 3):
        raise InvalidRound("expected a two- or three-candidate round")
    fields = {"algorithm", "parent", "timestamp", "nonce", "inputs", "extra_nonce"}
    candidates = []
    for row in rows:
        if type(row) is not dict or row.keys() not in (fields, fields | {"payment"}):
            raise InvalidRound("invalid candidate fields")
        algorithm, parent, inputs = row["algorithm"], row["parent"], row["inputs"]
        if type(algorithm) is not str or algorithm not in LANE_ORDER:
            raise InvalidRound("invalid algorithm")
        if type(parent) is not str or len(parent) != 64 or any(c not in "0123456789abcdef" for c in parent):
            raise InvalidRound("invalid parent identifier")
        if (type(inputs) is not list or len(inputs) > MAX_INPUTS or
                any(type(item) is not str or not 1 <= len(item) <= MAX_INPUT_CHARS for item in inputs)):
            raise InvalidRound("invalid candidate inputs")
        try:
            payment = decode_payment(row["payment"]) if "payment" in row else None
        except InvalidPayment as error:
            raise InvalidRound(str(error)) from error
        candidates.append(Candidate(algorithm, parent, row["timestamp"], row["nonce"],
                                    tuple(inputs), row["extra_nonce"], payment))
    return tuple(candidates)


class LocalNode:
    """Revalidates persisted work on open. Each ledger has a single node process."""

    def __init__(self, model: RoundModel, file: Path, *, read_only: bool = False):
        self.model = model
        self.best = model.genesis
        self.tips = {self.best.round_id: self.best}
        self.read_only = read_only
        self.db = (sqlite3.connect(file.resolve(strict=True).as_uri() + "?mode=ro", uri=True)
                   if read_only else sqlite3.connect(file))
        try:
            if read_only:
                self.db.execute("BEGIN")
            else:
                self.db.executescript("""
                    CREATE TABLE IF NOT EXISTS network (id INTEGER PRIMARY KEY CHECK (id = 1), genesis TEXT NOT NULL);
                    CREATE TABLE IF NOT EXISTS rounds (
                        round_id TEXT NOT NULL UNIQUE, bundle TEXT NOT NULL, observed_at INTEGER NOT NULL
                    );
                """)
                with self.db:
                    self.db.execute("INSERT OR IGNORE INTO network VALUES (1, ?)", (self.best.chain_id,))
            identity = self.db.execute("SELECT genesis FROM network WHERE id = 1").fetchone()
            if identity != (self.best.chain_id,):
                raise ValueError("database belongs to a different CATH development network")
            for round_id, bundle, observed_at in self.db.execute(
                "SELECT round_id, bundle, observed_at FROM rounds ORDER BY rowid"
            ):
                tip, _ = self.validate(decode(bundle), observed_at)
                if tip.round_id != round_id:
                    raise InvalidRound("invalid round id in local ledger")
                self.remember(tip)
        except BaseException:
            self.db.close()
            raise

    def __enter__(self) -> "LocalNode":
        return self

    def __exit__(self, *_):
        self.db.close()

    def validate(self, candidates: tuple[Candidate, ...], observed_at: int) -> tuple[Tip, tuple[Confirmed, ...]]:
        parent = self.tips.get(candidates[0].parent)
        if parent is None:
            raise InvalidRound("parent round required first")
        return self.model.seal(parent, candidates, observed_at)

    def remember(self, tip: Tip) -> None:
        self.tips[tip.round_id] = tip
        if prefer(tip, self.best):
            self.best = tip

    def submit(self, bundle: str, observed_at: int) -> tuple[Tip, tuple[Confirmed, ...]]:
        if self.read_only:
            raise ValueError("CATH development ledger is open for reading")
        candidates = decode(bundle)
        tip, accepted = self.validate(candidates, observed_at)
        if tip.round_id not in self.tips:
            with self.db:
                self.db.execute("INSERT INTO rounds VALUES (?, ?, ?)",
                                (tip.round_id, encode(candidates), observed_at))
            self.remember(tip)
        return tip, accepted

    def job(self, parent_id: str, algorithm: str, timestamp: int,
            inputs: tuple[str, ...], *, payment: PaymentBlock | None = None) -> tuple[Candidate, int]:
        parent = self.tips[parent_id]
        candidate = Candidate(algorithm, parent.round_id, timestamp, 0, inputs, payment=payment)
        return candidate, self.model.target(parent, algorithm)
