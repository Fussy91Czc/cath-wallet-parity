"""Read CATH mainnet headers and recover exact, uncapped mining targets.

The daemon stores normalized work capped per round for fork choice. The HTP
retarget and the holiday calculation use validated round timestamps instead.
Every replayed round is checked against the work stored in its headers.
"""
from collections import deque
from datetime import datetime, timezone
import fcntl
import json
from pathlib import Path
import re
import sys
import tempfile
import time
from urllib.request import Request, urlopen

GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
LANES = ("sha256d", "scrypt", "randomx")
PERIODS = (900, 3600, 21600, 86400, 604800, 2592000, 15552000, 31536000)
HASH = re.compile(r"[0-9a-f]{64}")
INITIAL = 1 << 254
SPACE = 1 << 256
WORK_SCALE = 1 << 32
MINUTES = 900
TICK_SCALE = 861
ROUND_TIMEOUT = 180
BATCH_LIMIT = 900
SCHEMA = 1


def reduction(stamp):
    date = datetime.fromtimestamp(stamp, timezone.utc)
    month_day = (date.month, date.day)
    if month_day == (1, 6):
        return 18
    if month_day in ((11, 2), (12, 25)):
        return 30
    century, year = divmod(date.year, 100)
    a = date.year % 19
    f = (century + 8) // 25
    g = (century - f + 1) // 3
    h = (19 * a + century - century // 4 - g + 15) % 30
    l = (32 + 2 * (century % 4) + 2 * (year // 4) - h - year % 4) % 7
    feast = h + l - 7 * ((a + 11 * h + 22 * l) // 451) + 114
    return 25 if month_day == (feast // 31, feast % 31 + 1) else 0


def mining_target(outcomes, holiday, classic):
    target = outcomes * 100 // (100 - holiday) - 1
    if not classic:
        return target
    shift = (target.bit_length() + 7) // 8 - 3
    if shift <= 0:
        return target
    mantissa = target >> (shift * 8)
    if mantissa & 0x800000:
        shift += 1
    return (target >> (shift * 8)) << (shift * 8)


def initial_state():
    return {
        "schema": SCHEMA, "height": 0, "hash": GENESIS, "rounds": 0,
        "time": 0, "ticks": 0, "times": [0],
        "lanes": [[INITIAL, 0, 0, []] for _ in LANES],
        "history": [], "recent": [],
    }


def parse_round(rows, state):
    stamp = rows[0]["timestamp"]
    indexes = [LANES.index(h["htp_algorithm"]) for h in rows]
    if len(rows) not in (2, 3) or sorted(set(indexes)) != indexes:
        raise ValueError("Unexpected HTP round lanes")
    if type(stamp) is not int or stamp <= state["time"]:
        raise ValueError("Unexpected HTP round time")

    previous = state["hash"]
    height = state["height"]
    for row in rows:
        height += 1
        if (row["height"] != height or row["prev_hash"] != previous or
                row["timestamp"] != stamp or not HASH.fullmatch(row["hash"])):
            raise ValueError("CATH headers are not consecutive")
        previous = row["hash"]

    median = sorted(state["times"])[len(state["times"]) // 2]
    holiday = reduction(median)
    targets = [mining_target(lane[0], holiday, i != 2) for i, lane in enumerate(state["lanes"])]
    work = [INITIAL * WORK_SCALE // (targets[i] + 1) for i in indexes]
    # std::max_element chooses the first equal maximum.
    biggest = work.index(max(work))
    second = max(v for i, v in enumerate(work) if i != biggest)
    work[biggest] = min(work[biggest], 2 * second)
    if [int(row["wide_difficulty"], 16) for row in rows] != work:
        raise ValueError("Retarget replay disagrees with chain work")

    return stamp, indexes, targets, holiday


def confirm(lane, round_number, ticks):
    outcomes, last_round, last_ticks, old = lane
    samples = [*old, ticks - last_ticks][-8:] if last_round == round_number - 1 and last_round else []
    if len(samples) >= 4:
        ordered = sorted(samples)
        if len(ordered) >= 6:
            ordered = ordered[1:-1]
        expected = TICK_SCALE * ROUND_TIMEOUT * len(ordered)
        elapsed = min(2 * expected, max(expected // 2, sum(ordered)))
        outcomes = outcomes * (7 * expected + elapsed) // (8 * expected)
        outcomes = min(SPACE * 7 // 10, max(1 << 192, outcomes))
    return [outcomes, round_number, ticks, samples]


def apply(rows, state, recent):
    stamp, indexes, targets, holiday = parse_round(rows, state)
    difficulty = [SPACE / (target + 1) for target in targets]
    start = state["time"]
    if start:
        # A round contributes work over its actual wall-clock interval. The
        # fraction overlapping the window prevents partial intervals from
        # inflating the network estimate.
        recent.append([start, stamp, [d if i in indexes else 0 for i, d in enumerate(difficulty)]])
    cutoff = stamp - MINUTES
    while recent and recent[0][1] <= cutoff:
        recent.popleft()
    rates = [None] * len(LANES)
    if recent:
        elapsed = stamp - max(cutoff, recent[0][0])
        if elapsed >= 60:
            rates = [sum(w[i] * (end - max(cutoff, begin)) / (end - begin)
                         for begin, end, w in recent) / elapsed for i in range(len(LANES))]
    state["history"].append([stamp, difficulty, rates])
    state["height"], state["hash"] = rows[-1]["height"], rows[-1]["hash"]
    state["ticks"] += (stamp - start) * (TICK_SCALE * 100 // (100 - holiday))
    state["rounds"] += 1
    state["time"] = stamp
    state["times"] = [*state["times"], stamp][-11:]
    if len(indexes) == 3:
        state["lanes"] = [confirm(lane, state["rounds"], state["ticks"]) for lane in state["lanes"]]


def replay(state, headers):
    recent = deque(state["recent"])
    current = []
    for header in headers:
        if current and current[0]["timestamp"] != header["timestamp"]:
            apply(current, state, recent)
            current = []
        current.append(header)
    if current:
        apply(current, state, recent)
    state["recent"] = list(recent)
    if state["history"]:
        cutoff = state["time"] - max(PERIODS)
        if state["history"][0][0] < cutoff:
            state["history"] = [row for row in state["history"] if row[0] >= cutoff]


def compact(state):
    end = state["time"]
    timestamps = sorted(state["times"])
    holiday = reduction(timestamps[len(timestamps) // 2])
    targets = [mining_target(lane[0], holiday, i != 2) for i, lane in enumerate(state["lanes"])]
    next_difficulty = [SPACE / (target + 1) for target in targets]
    windows = {}
    history = state["history"]
    for period in PERIODS:
        start = end - period
        step = max(1, (period + 119) // 120)
        buckets = {}
        for row in reversed(history):
            if row[0] < start:
                break
            buckets.setdefault((row[0] - start) // step, row)
        ordered = sorted(buckets.values(), key=lambda row: row[0])
        windows[str(period)] = {
            lane: [[stamp, d[i], h[i]] for stamp, d, h in ordered]
            for i, lane in enumerate(LANES)
        }
    return {"genesis": GENESIS, "height": state["height"], "end": end,
            "observed": int(time.time()), "current": history[-1] if history else None,
            "next_difficulty": next_difficulty,
            "next_targets": [f"{target:064x}" for target in targets], "windows": windows}


def rpc(port, method, **params):
    data = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}).encode()
    req = Request(f"http://127.0.0.1:{port}/json_rpc", data=data, headers={"Content-Type": "application/json"})
    with urlopen(req, timeout=5) as response:
        reply = json.loads(response.read(3_000_000))
    result = reply.get("result", {})
    if result.get("status") != "OK":
        raise ValueError("CATH RPC refused the read")
    return result


def get_header(port, height):
    return rpc(port, "get_block_header_by_height", height=height)["block_header"]


def read_json(path):
    try:
        return json.loads(path.read_text())
    except (OSError, ValueError):
        return {}


def write_json(path, value):
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as stream:
        temp = Path(stream.name)
        try:
            json.dump(value, stream, separators=(",", ":"), allow_nan=False)
            stream.flush()
            temp.replace(path)
        finally:
            temp.unlink(missing_ok=True)


def refresh(port, directory):
    directory.mkdir(mode=0o700, exist_ok=True)
    if directory.is_symlink() or directory.stat().st_uid != __import__("os").getuid():
        raise ValueError("Invalid CATH telemetry directory")
    state_file, public_file = directory / "state.json", directory / "network.json"
    with (directory / "refresh.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return
        if time.time() - read_json(public_file).get("observed", 0) < 30:
            return
        if get_header(port, 0)["hash"] != GENESIS:
            raise ValueError("Unexpected CATH genesis")
        tip = rpc(port, "get_last_block_header")["block_header"]
        state = read_json(state_file)
        if (state.get("schema") != SCHEMA or state["height"] > tip["height"] or
                get_header(port, state["height"])["hash"] != state["hash"]):
            state = initial_state()
        start = state["height"] + 1
        end = min(tip["height"], start + BATCH_LIMIT - 1)
        if start <= end:
            # When catching up in chunks, keep one lookahead header so a
            # chunk never records only a fraction of a closed round.
            limit = min(tip["height"], end + 1)
            headers = []
            for first in range(start, limit + 1, 200):
                last = min(limit, first + 199)
                headers.extend(rpc(port, "get_block_headers_range", start_height=first, end_height=last)["headers"])
            if len(headers) != limit - start + 1:
                raise ValueError("Missing CATH block headers")
            if limit < tip["height"] or limit > end:
                edge = headers[-1]["timestamp"]
                while headers and headers[-1]["timestamp"] == edge:
                    headers.pop()
            if not headers:
                raise ValueError("No complete CATH rounds returned")
            replay(state, headers)
            if get_header(port, state["height"])["hash"] != state["hash"]:
                raise ValueError("Chain changed during history update")
            write_json(state_file, state)
        write_json(public_file, compact(state))


if __name__ == "__main__":
    port = int(sys.argv[1])
    if not 1 <= port <= 65535:
        sys.exit(2)
    refresh(port, Path(sys.argv[2]))
