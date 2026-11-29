"""Proof of work for the local CATH development network."""
from ctypes import CDLL, POINTER, byref, c_char_p, c_int, c_size_t, c_ubyte, c_void_p
from dataclasses import replace
from hashlib import sha256, scrypt
from pathlib import Path
from struct import Struct

from compact import compact
from htp import CLASSIC_ALGORITHMS, Candidate, LANE_ORDER, digest

RANDOMX_HEADER = Struct("<BB5s32sI32sQ")
RANDOMX_NONCE_OFFSET = 39
RANDOMX_NONCE_BYTES = 4
CLASSIC_HEADER = Struct("<I32s32sIII")
DEV_HEADER_VERSION = 0x20000000


def sha256d(data: bytes) -> bytes:
    return sha256(sha256(data).digest()).digest()


def classic_version(candidate: Candidate) -> int:
    return DEV_HEADER_VERSION | LANE_ORDER[candidate.algorithm]


def payload_commitment(candidate: Candidate, legacy_domain: str) -> bytes:
    if candidate.payment is not None:
        return bytes.fromhex(candidate.payment.commitment())
    return bytes.fromhex(digest(legacy_domain, candidate.inputs))


def coinbase_parts(candidate: Candidate) -> tuple[bytes, bytes]:
    """Development coinbase that commits the payload and the full UTC time."""
    commitment = payload_commitment(candidate, "CATH-devnet-inputs-v1")
    script = b"\x04CATH\x20" + commitment + b"\x08" + candidate.timestamp.to_bytes(8, "little") + b"\x08"
    prefix = b"\x01\x00\x00\x00\x01" + bytes(32) + b"\xff" * 4 + bytes([len(script) + 8]) + script
    suffix = b"\xff" * 4 + b"\x01" + bytes(8) + b"\x01\x51" + bytes(4)
    return prefix, suffix


def header(candidate: Candidate, target: int) -> bytes:
    if candidate.algorithm in CLASSIC_ALGORITHMS:
        prefix, suffix = coinbase_parts(candidate)
        root = sha256d(prefix + bytes.fromhex(candidate.extra_nonce) + suffix)
        return CLASSIC_HEADER.pack(
            classic_version(candidate), bytes.fromhex(candidate.parent)[::-1], root,
            candidate.timestamp & 0xFFFFFFFF, compact(target), candidate.nonce,
        )
    # The first 39 bytes follow the field widths expected by an rx/0 miner.
    # The trailer independently commits the full timestamp and the payload.
    timestamp_prefix = bytes(
        ((candidate.timestamp >> (7 * index)) & 0x7F) | (0x80 if index < 4 else 0)
        for index in range(5)
    )
    return RANDOMX_HEADER.pack(
        12, 12, timestamp_prefix, bytes.fromhex(candidate.parent), candidate.nonce,
        payload_commitment(candidate, "CATH-devnet-randomx-inputs-v4"), candidate.timestamp,
    )


def scrypt_1024(data: bytes) -> bytes:
    return scrypt(data, salt=data, n=1024, r=1, p=1, dklen=32)


class RandomX:
    """One light-mode RandomX VM, used serially by one development node."""

    def __init__(self, library: Path, key: bytes):
        self.lib = CDLL(str(library.resolve(strict=True)))
        self.cache = None
        self.vm = None
        self.lib.randomx_get_flags.argtypes = []
        self.lib.randomx_get_flags.restype = c_int
        self.lib.randomx_alloc_cache.argtypes = [c_int]
        self.lib.randomx_alloc_cache.restype = c_void_p
        self.lib.randomx_init_cache.argtypes = [c_void_p, c_char_p, c_size_t]
        self.lib.randomx_init_cache.restype = None
        self.lib.randomx_create_vm.argtypes = [c_int, c_void_p, c_void_p]
        self.lib.randomx_create_vm.restype = c_void_p
        self.lib.randomx_calculate_hash.argtypes = [c_void_p, c_char_p, c_size_t, POINTER(c_ubyte * 32)]
        self.lib.randomx_calculate_hash.restype = None
        self.lib.randomx_destroy_vm.argtypes = [c_void_p]
        self.lib.randomx_destroy_vm.restype = None
        self.lib.randomx_release_cache.argtypes = [c_void_p]
        self.lib.randomx_release_cache.restype = None

        self.cache = self.lib.randomx_alloc_cache(0)
        if not self.cache:
            raise RuntimeError("RandomX could not allocate its cache")
        self.lib.randomx_init_cache(self.cache, key, len(key))
        # Use only hardware AES and JIT if this library recommends them.
        flags = self.lib.randomx_get_flags() & (2 | 8)
        self.vm = self.lib.randomx_create_vm(flags, self.cache, None)
        if not self.vm:
            self.close()
            raise RuntimeError("RandomX could not create a light-mode VM")

    def __enter__(self) -> "RandomX":
        return self

    def __exit__(self, *_):
        self.close()

    def close(self) -> None:
        if self.vm:
            self.lib.randomx_destroy_vm(self.vm)
            self.vm = None
        if self.cache:
            self.lib.randomx_release_cache(self.cache)
            self.cache = None

    def __call__(self, data: bytes) -> bytes:
        if not self.vm:
            raise RuntimeError("RandomX VM is closed")
        output = (c_ubyte * 32)()
        self.lib.randomx_calculate_hash(self.vm, data, len(data), byref(output))
        return bytes(output)


class ProofOfWork:
    def __init__(self, randomx: RandomX):
        self.hashers = {"sha256d": sha256d, "scrypt": scrypt_1024, "randomx": randomx}

    def __call__(self, candidate: Candidate, target: int) -> int:
        return int.from_bytes(self.hashers[candidate.algorithm](header(candidate, target)), "little")


def mine(template: Candidate, target: int, proof: ProofOfWork, attempts: int = 100_000) -> Candidate:
    for nonce in range(attempts):
        candidate = replace(template, nonce=nonce)
        if proof(candidate, target) <= target:
            return candidate
    raise RuntimeError("nonce search exhausted for " + template.algorithm)
