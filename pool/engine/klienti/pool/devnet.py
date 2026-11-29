"""Two-process reproducible smoke test with real PoW and separate SQLite ledgers."""
import argparse
from dataclasses import replace
from datetime import datetime, timezone
import json
from pathlib import Path

from htp import ALGORITHMS, HASH_SPACE, Candidate, InvalidRound, Parameters, RoundModel, genesis
from node import LocalNode, decode, encode
from pow import ProofOfWork, RandomX, mine

START = int(datetime(2026, 12, 24, 23, 50, tzinfo=timezone.utc).timestamp())
PARAMETERS = Parameters((HASH_SPACE // 4 - 1, HASH_SPACE // 3 - 1, HASH_SPACE // 5 - 1))
CALENDAR_V2_PARAMETERS = replace(PARAMETERS, calendar_version=2)
CALENDAR_V3_PARAMETERS = replace(PARAMETERS, calendar_version=3)


def calendar_options(parser):
    choices = parser.add_mutually_exclusive_group()
    choices.add_argument("--calendar-v2", dest="parameters", action="store_const", const=CALENDAR_V2_PARAMETERS)
    choices.add_argument("--calendar-v3", dest="parameters", action="store_const", const=CALENDAR_V3_PARAMETERS)
    parser.set_defaults(parameters=PARAMETERS)
ROUNDS = 14


def expect(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def make_round(node: LocalNode, proof: ProofOfWork, parent_id: str, timestamp: int,
               name: str, algorithms: tuple[str, ...] = ALGORITHMS) -> tuple[Candidate, ...]:
    found = []
    for algorithm in algorithms:
        inputs = (f"test-input-{name}-{algorithm}",)
        template, target = node.job(parent_id, algorithm, timestamp, inputs)
        found.append(mine(template, target, proof, attempts=300))
    return tuple(found)


def snapshot(node: LocalNode) -> dict:
    tip = node.best
    return {
        "chain_id": tip.chain_id,
        "tip": tip.round_id,
        "round": tip.round_number,
        "confirmed_blocks": tip.block_count,
        "known_rounds": len(node.tips) - 1,
        "accumulated_work": tip.work,
        "chain_time_utc": datetime.fromtimestamp(tip.median_time, tz=timezone.utc).isoformat(),
        "blessing_active": node.model.parameters.is_blessing(tip.median_time),
        "base_targets_hex": {name: hex(lane.base_target) for name, lane in zip(ALGORITHMS, tip.lanes)},
    }


def produce(data: Path, model: RoundModel, proof: ProofOfWork) -> dict:
    ledger = data / "node-a.sqlite"
    transcript = data / "rounds.json"
    expect(not ledger.exists() and not transcript.exists(), "choose a fresh data directory")
    records = []
    with LocalNode(model, ledger) as node:
        start = node.best
        first_time = START + 150
        first = make_round(node, proof, start.round_id, first_time, "first")
        competing = make_round(node, proof, start.round_id, first_time, "competing")
        first_tip, _ = node.submit(encode(first), first_time)
        competing_tip, _ = node.submit(encode(competing), first_time)
        preferred = node.best
        lower = competing_tip if first_tip == preferred else first_tip
        preferred_bundle, lower_bundle = (first, competing) if first_tip == preferred else (competing, first)
        records += [[first_time, encode(preferred_bundle)], [first_time, encode(lower_bundle)]]

        late_time = first_time + 180
        extension = make_round(node, proof, lower.round_id, late_time, "without-randomx", ALGORITHMS[:2])
        extension_tip, blocks = node.submit(encode(extension), late_time)
        expect(node.best == extension_tip and len(blocks) == 2, "node did not reorganize onto the heavier branch")
        expect(preferred.spent.isdisjoint(node.best.spent), "orphan inputs are still consumed")
        records.append([late_time, encode(extension)])
        first_headers = {candidate.algorithm: f"{proof(candidate, node.model.target(start, candidate.algorithm)):064x}" for candidate in first}

        saw_holiday = False
        for round_number in range(3, ROUNDS + 1):
            parent = node.best
            stamp = parent.closed_at + 150
            trio = make_round(node, proof, parent.round_id, stamp, str(round_number))
            saw_holiday |= model.parameters.is_blessing(parent.median_time)
            node.submit(encode(trio), stamp)
            records.append([stamp, encode(trio)])
        expect(saw_holiday, "generated proof of work did not cross the holiday")
        expect(any(lane.base_target != initial for lane, initial in
                   zip(node.best.lanes, model.parameters.base_targets)), "retarget did not run")

        bad_time = node.best.closed_at + 150
        trio = make_round(node, proof, node.best.round_id, bad_time, "invalid-test")
        template = trio[0]
        target = node.model.target(node.best, template.algorithm)
        invalid = next(candidate for nonce in range(300)
                       if proof(candidate := replace(template, nonce=nonce), target) > target)
        current = node.best
        try:
            node.submit(encode((invalid, *trio[1:])), bad_time)
        except InvalidRound as error:
            expect("proof of work" in str(error), "unexpected rejection reason")
        else:
            raise RuntimeError("invalid proof of work was accepted")
        expect(current == node.best, "invalid proof changed the active tip")
        summary = snapshot(node)

    with LocalNode(model, ledger) as node:
        expect(snapshot(node) == summary, "reopening node A changed its chain")

    transcript.write_text(json.dumps(records), encoding="utf-8")
    return {"node": "A", "reorganized": True, "invalid_proof_rejected": True,
            "persisted_head_verified": True, "first_pow_hex_le_integer": first_headers, "chain": summary}


def replay(data: Path, model: RoundModel) -> dict:
    ledger = data / "node-b.sqlite"
    expect(not ledger.exists(), "choose a fresh replay database")
    records = json.loads((data / "rounds.json").read_text(encoding="utf-8"))
    with LocalNode(model, ledger) as node:
        # A second receiver sees the equal-work candidates in reverse order.
        for observed_at, bundle in [records[1], records[0], *records[2:]]:
            node.submit(encode(tuple(reversed(decode(bundle)))), observed_at)
        summary = snapshot(node)
    with LocalNode(model, ledger) as node:
        expect(snapshot(node) == summary, "reopening node B changed its chain")
    return {"node": "B", "persisted_head_verified": True, "chain": summary}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("produce", "replay"))
    parser.add_argument("--randomx-lib", required=True, type=Path)
    parser.add_argument("--data-dir", required=True, type=Path)
    calendar_options(parser)
    args = parser.parse_args()
    parameters = args.parameters
    args.data_dir.mkdir(parents=True, exist_ok=True)
    key = bytes.fromhex(genesis(parameters, START).chain_id)
    with RandomX(args.randomx_lib, key) as randomx:
        proof = ProofOfWork(randomx)
        model = RoundModel(parameters, START, proof)
        result = produce(args.data_dir, model, proof) if args.mode == "produce" else replay(args.data_dir, model)
        print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
