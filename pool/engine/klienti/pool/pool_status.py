"""Per-algorithm statistics in the format consumed by the CATH website."""
from collections import defaultdict
from collections.abc import Mapping, Collection
import json
from pathlib import Path
from tempfile import NamedTemporaryFile

from htp import ALGORITHMS, HASH_SPACE

HOUR = 3600
MINUTES_IN_RATE = 5
MAX_HOURS = 7 * 24


class PoolStatus:
    def __init__(self):
        self.hourly = {name: defaultdict(float) for name in ALGORITHMS}
        self.minute = {name: defaultdict(float) for name in ALGORITHMS}

    def record(self, name: str, when: int, target: int) -> None:
        work = HASH_SPACE / (target + 1)
        self.hourly[name][when // HOUR] += work
        self.minute[name][when // 60] += work
        self.prune(name, when)

    def prune(self, name: str, now: int) -> None:
        for buckets, minimum in ((self.hourly[name], now // HOUR - MAX_HOURS + 1),
                                 (self.minute[name], now // 60 - MINUTES_IN_RATE + 1)):
            for slot in tuple(buckets):
                if slot < minimum:
                    del buckets[slot]

    def snapshot(self, now: int, ports: Mapping[str, int], miners: Mapping[str, Collection],
                 blocks: Mapping[str, int], status: str = "online") -> dict:
        algorithms = {}
        for name in ALGORITHMS:
            self.prune(name, now)
            hour, minute = now // HOUR, now // 60
            current = max(1, now % HOUR)
            history = [round(self.hourly[name].get(slot, 0) / (current if slot == hour else HOUR), 6)
                       for slot in range(hour - MAX_HOURS + 1, hour + 1)]
            recent = sum(self.minute[name].get(slot, 0)
                         for slot in range(minute - MINUTES_IN_RATE + 1, minute + 1))
            algorithms[name] = {"port": ports[name], "hashrate": round(recent / (MINUTES_IN_RATE * 60), 6),
                                "miners": len(miners[name]), "blocks": blocks[name],
                                "history": {"24": history[-24:], "168": history}}
        return {"status": status, "algorithms": algorithms}


def write_status(path: Path, data: dict) -> None:
    temp = None
    try:
        with NamedTemporaryFile(mode="w", dir=path.parent, prefix=".cath-status-",
                                delete=False, encoding="utf-8") as file:
            temp = Path(file.name)
            json.dump(data, file, allow_nan=False, separators=(",", ":"))
            file.write("\n")
        temp.replace(path)
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)
