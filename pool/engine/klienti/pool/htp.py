"""Experimental consensus for CATH development nodes."""
from dataclasses import dataclass, replace
from datetime import date
from hashlib import sha256
import json
from typing import Callable

from compact import compact, target_from_bits
from payments import InvalidPayment, PaymentBlock, check_payment_shape

ALGORITHMS = ("sha256d", "scrypt", "randomx")
LANE_ORDER = {name: index for index, name in enumerate(ALGORITHMS)}
CLASSIC_ALGORITHMS = ALGORITHMS[:2]
ZERO_EXTRA_NONCE = "0" * 16
TIMESTAMP_WINDOW = 11
FUTURE_DRIFT = 120
ROUND_TIMEOUT = 180
DAY = 86_400
EPOCH = date(1970, 1, 1)
MIN_TIME = 0
MAX_TIME = (date.max.toordinal() - EPOCH.toordinal() + 1) * DAY - 1
HASH_SPACE = 1 << 256
WORK_SCALE = 1 << 32
RETARGET_SECONDS = 180
RETARGET_WINDOW = 8
RETARGET_MIN_SAMPLES = 4

ATOMS = 10**8
BLOCKS_PER_HALVING = 2_125_000
INITIAL_REWARD = 200 * ATOMS
TAIL_REWARD = 75 * (ATOMS // 10)
MAIN_ALLOCATION = 850_000_000 * ATOMS
HALVING_BLOCKS = INITIAL_REWARD.bit_length() * BLOCKS_PER_HALVING
GENESIS_ALLOCATION = 150_000_000 * ATOMS
STAKING_RESERVE = 2_000_000_000 * ATOMS


class InvalidRound(ValueError):
    pass


def utc_day(timestamp: int) -> date:
    return date.fromordinal(EPOCH.toordinal() + timestamp // DAY)


def western_easter(year: int) -> date:
    """Gregorian computus."""
    century, year_of_century = divmod(year, 100)
    a = year % 19
    d, e = divmod(century, 4)
    f = (century + 8) // 25
    g = (century - f + 1) // 3
    h = (19 * a + century - d - g + 15) % 30
    i, k = divmod(year_of_century, 4)
    correction = (32 + 2 * e + 2 * i - h - k) % 7
    m = (a + 11 * h + 22 * correction) // 451
    month, day_index = divmod(h + correction - 7 * m + 114, 31)
    return date(year, month, day_index + 1)


def digest(domain: str, fields: object) -> str:
    encoded = json.dumps([domain, fields], ensure_ascii=True, separators=(",", ":"))
    return sha256(encoded.encode("ascii")).hexdigest()


@dataclass(frozen=True)
class Parameters:
    base_targets: tuple[int, int, int]
    events: tuple[date, ...] = ()
    calendar_version: int = 1

    def __post_init__(self) -> None:
        if type(self.calendar_version) is not int or self.calendar_version not in (1, 2, 3):
            raise ValueError("unknown holiday calendar version")
        if len(self.base_targets) != 3 or any(
            type(target) is not int or not 2 <= target < self.base_limit
            for target in self.base_targets
        ):
            raise ValueError("each lane needs a target with room for the holiday adjustment")
        if any(type(event) is not date or event < EPOCH for event in self.events):
            raise ValueError("one-time events must be UTC dates in the model's range")
        object.__setattr__(self, "base_targets", tuple(self.base_targets))
        object.__setattr__(self, "events", tuple(sorted(set(self.events))))

    @property
    def base_limit(self) -> int:
        """Maximum number of acceptable hashes before a holiday adjustment."""
        return (7 * HASH_SPACE // 10 if self.calendar_version >= 2
                else 3 * HASH_SPACE // 4)

    @property
    def ticks_per_second(self) -> int:
        return {1: 3, 2: 21, 3: 861}[self.calendar_version]

    def difficulty_reduction(self, timestamp: int) -> int:
        day = utc_day(timestamp)
        month_day = day.month, day.day
        if self.calendar_version >= 3 and month_day == (1, 6):
            return 18
        if self.calendar_version >= 2 and month_day in ((11, 2), (12, 25)):
            return 30
        if month_day == (12, 25) or day == western_easter(day.year) or day in self.events:
            return 25
        return 0

    def is_blessing(self, timestamp: int) -> bool:
        return self.difficulty_reduction(timestamp) != 0

    def normalized_tick_rate(self, timestamp: int) -> int:
        return self.ticks_per_second * 100 // (100 - self.difficulty_reduction(timestamp))

    def target(self, algorithm: str, timestamp: int, base_target: int | None = None) -> int:
        base = self.base_targets[LANE_ORDER[algorithm]] if base_target is None else base_target
        return (base + 1) * 100 // (100 - self.difficulty_reduction(timestamp)) - 1


@dataclass(frozen=True)
class LaneState:
    # The calendar fixes the tick scale so each holiday multiplier is integral.
    base_target: int
    last_round: int = 0
    last_ticks: int = 0
    samples: tuple[int, ...] = ()

    def confirm(self, round_number: int, ticks: int, initial: int,
                parameters: Parameters) -> "LaneState":
        if not self.last_round or self.last_round != round_number - 1:
            return LaneState(self.base_target, round_number, ticks)
        sample = ticks - self.last_ticks
        samples = (*self.samples, sample)[-RETARGET_WINDOW:]
        if len(samples) < RETARGET_MIN_SAMPLES:
            return LaneState(self.base_target, round_number, ticks, samples)

        # Drop both extremes once there are enough observations to retain a useful window.
        ordered = sorted(samples)
        window = ordered[1:-1] if len(ordered) >= 6 else ordered
        expected = parameters.ticks_per_second * RETARGET_SECONDS * len(window)
        elapsed = min(2 * expected, max(expected // 2, sum(window)))
        # Smooth the ratio around 1; a single update is between 0.9375x and 1.125x.
        outcomes = (self.base_target + 1) * (7 * expected + elapsed) // (8 * expected)
        minimum = max(3, (initial + 1) // 16)
        maximum = min(parameters.base_limit, (initial + 1) * 16)
        return LaneState(min(maximum, max(minimum, outcomes)) - 1, round_number, ticks, samples)


@dataclass(frozen=True)
class Tip:
    chain_id: str
    round_id: str
    round_number: int
    closed_at: int
    recent_times: tuple[int, ...]
    block_count: int
    spent: frozenset[str]
    work: int
    normalized_ticks: int
    lanes: tuple[LaneState, ...]

    @property
    def median_time(self) -> int:
        ordered = sorted(self.recent_times)
        return ordered[len(ordered) // 2]


@dataclass(frozen=True)
class Candidate:
    algorithm: str
    parent: str
    timestamp: int
    nonce: int
    inputs: tuple[str, ...] = ()
    extra_nonce: str = ZERO_EXTRA_NONCE
    payment: PaymentBlock | None = None

    @property
    def work_id(self) -> str:
        fields = [self.algorithm, self.parent, self.timestamp, self.nonce, self.inputs, self.extra_nonce]
        if self.payment is not None:
            return digest("CATH-HTP-development-payment-candidate-v1",
                          [*fields, self.payment.commitment()])
        return digest("CATH-HTP-devnet-candidate-v4", fields)


@dataclass(frozen=True)
class Confirmed:
    candidate: Candidate
    block_number: int
    subsidy_atoms: int


def genesis(parameters: Parameters, timestamp: int) -> Tip:
    if type(timestamp) is not int or not MIN_TIME <= timestamp <= MAX_TIME:
        raise ValueError("invalid initial model timestamp")
    identity = [timestamp, parameters.base_targets, [day.isoformat() for day in parameters.events]]
    if parameters.calendar_version >= 2:
        round_id = digest("CATH-HTP-devnet-genesis-v5", [*identity, parameters.calendar_version])
    else:
        round_id = digest("CATH-HTP-devnet-genesis-v4", identity)
    lanes = tuple(LaneState(target) for target in parameters.base_targets)
    return Tip(round_id, round_id, 0, timestamp, (timestamp,), 0, frozenset(), 0, 0, lanes)


def subsidy(block_number: int) -> int:
    if type(block_number) is not int or block_number < 1:
        raise ValueError("the first mined block has ordinal 1")
    era = (block_number - 1) // BLOCKS_PER_HALVING
    if block_number <= HALVING_BLOCKS:
        return INITIAL_REWARD >> era
    remainder = MAIN_ALLOCATION - halving_total()
    if block_number == HALVING_BLOCKS + 1 and remainder:
        return remainder
    return TAIL_REWARD


def halving_total() -> int:
    """Sum of nonzero halving-era rewards in whole atomic units."""
    return BLOCKS_PER_HALVING * sum(
        INITIAL_REWARD >> era for era in range(INITIAL_REWARD.bit_length())
    )


def prefer(candidate: Tip, current: Tip) -> bool:
    if candidate.chain_id != current.chain_id:
        raise ValueError("cannot compare tips of different networks")
    return (candidate.work > current.work or
            (candidate.work == current.work and candidate.round_id < current.round_id))


def round_work(targets: tuple[int, ...], initial_targets: tuple[int, ...]) -> int:
    proofs = sorted((initial + 1) * WORK_SCALE // (target + 1)
                    for target, initial in zip(targets, initial_targets, strict=True))
    return sum(proofs[:-1]) + min(proofs[-1], 2 * proofs[-2])


class RoundModel:
    """Checks round evidence against a known parent using an injected PoW verifier."""

    payment_enabled = False

    def __init__(self, parameters: Parameters, start_time: int, work_hash: Callable[[Candidate, int], int]):
        self.parameters = parameters
        self.genesis = genesis(parameters, start_time)
        self.work_hash = work_hash

    def target(self, parent: Tip, algorithm: str) -> int:
        level = parent.lanes[LANE_ORDER[algorithm]].base_target
        effective = self.parameters.target(algorithm, parent.median_time, level)
        return target_from_bits(compact(effective)) if algorithm in CLASSIC_ALGORITHMS else effective

    def seal(self, parent: Tip, candidates: tuple[Candidate, ...],
             observed_at: int) -> tuple[Tip, tuple[Confirmed, ...]]:
        if parent.chain_id != self.genesis.chain_id:
            raise InvalidRound("parent belongs to a different model network")
        if type(observed_at) is not int or not MIN_TIME <= observed_at <= MAX_TIME:
            raise InvalidRound("invalid observation time")
        if len(candidates) not in (2, 3):
            raise InvalidRound("a round needs two or three lanes")
        lanes = {candidate.algorithm for candidate in candidates}
        if len(lanes) != len(candidates) or not lanes <= LANE_ORDER.keys():
            raise InvalidRound("duplicate or unknown lane")

        pending_inputs: set[str] = set()
        ordered = sorted(candidates, key=lambda item: LANE_ORDER[item.algorithm])
        latest_allowed = min(observed_at + FUTURE_DRIFT, MAX_TIME)
        median = parent.median_time
        for candidate in ordered:
            if candidate.parent != parent.round_id:
                raise InvalidRound("candidate belongs to a different parent")
            if type(candidate.timestamp) is not int or not median < candidate.timestamp <= latest_allowed:
                raise InvalidRound("candidate timestamp outside the accepted window")
            classic = candidate.algorithm in CLASSIC_ALGORITHMS
            if type(candidate.nonce) is not int or not 0 <= candidate.nonce < 1 << 32:
                raise InvalidRound("invalid nonce")
            extra = candidate.extra_nonce
            if (type(extra) is not str or len(extra) != 16 or
                    any(c not in "0123456789abcdef" for c in extra) or
                    (not classic and extra != ZERO_EXTRA_NONCE)):
                raise InvalidRound("invalid extra nonce")
            if (candidate.payment is not None) != self.payment_enabled:
                raise InvalidRound("candidate payment payload does not match this development network")
            if self.payment_enabled:
                if candidate.inputs != ():
                    raise InvalidRound("model inputs are forbidden on the payment development network")
                try:
                    check_payment_shape(candidate.payment)
                except InvalidPayment as error:
                    raise InvalidRound(str(error)) from error
            if any(type(item) is not str or not item for item in candidate.inputs):
                raise InvalidRound("invalid model input identifier")
            unique_inputs = set(candidate.inputs)
            if len(unique_inputs) != len(candidate.inputs) or unique_inputs & (pending_inputs | parent.spent):
                raise InvalidRound("input reused in this round or its ancestry")
            pending_inputs.update(unique_inputs)

        closed_at = max(item.timestamp for item in ordered)
        if closed_at <= parent.closed_at:
            raise InvalidRound("at least one timestamp must advance the round clock")
        timed_out = len(ordered) == 2
        if timed_out and min(item.timestamp for item in ordered) < parent.closed_at + ROUND_TIMEOUT:
            raise InvalidRound("two-lane round requires fresh work after its UTC-independent timeout")

        confirmation = []
        targets = []
        initial_targets = []
        lane_states = list(parent.lanes)
        round_number = parent.round_number + 1
        tick_rate = self.parameters.normalized_tick_rate(median)
        ticks = parent.normalized_ticks + (closed_at - parent.closed_at) * tick_rate

        for block_number, candidate in enumerate(ordered, parent.block_count + 1):
            index = LANE_ORDER[candidate.algorithm]
            target = self.target(parent, candidate.algorithm)
            value = self.work_hash(candidate, target)
            if type(value) is not int or not 0 <= value <= target:
                raise InvalidRound("insufficient proof of work")
            initial = self.parameters.base_targets[index]
            if not timed_out:
                lane_states[index] = lane_states[index].confirm(round_number, ticks, initial, self.parameters)
            targets.append(target)
            initial_targets.append(initial)
            confirmation.append(Confirmed(candidate, block_number, subsidy(block_number)))

        round_id = digest("CATH-HTP-devnet-round-v4", [parent.round_id, [item.work_id for item in ordered]])
        recent_times = (*parent.recent_times, closed_at)[-TIMESTAMP_WINDOW:]
        total_work = parent.work + round_work(tuple(targets), tuple(initial_targets))
        tip = replace(parent, round_id=round_id, round_number=round_number,
                      closed_at=closed_at, recent_times=recent_times,
                      block_count=parent.block_count + len(ordered), spent=parent.spent | pending_inputs,
                      work=total_work, normalized_ticks=ticks, lanes=tuple(lane_states))
        return tip, tuple(confirmation)
