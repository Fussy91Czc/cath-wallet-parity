"""Offline verification of a CATH wallet's public proof for the founder genesis candidate."""
import argparse
import json
from pathlib import Path

from verify_candidate import ALPHABET, ORDER, address_keys, hash_scalar, keccak256, point, require, scalar, sodium, varint

GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
FOUNDER = "C3TUcfg3iBc8Yuz6dadivrdE3iq3k5a3kUNZMcrSDhJxi2zg27XDcawbwZZS1iD5gdBK2KT8WqJAZGTt7ZZJjc7v5rnRuXH"
DOMAIN = b"MoneroMessageSignature\0"  # Byte-for-byte inherited native CryptoNote SigV2 domain.
IDENTITY = bytes([1]) + bytes(31)


def decode_signature(value):
    require(isinstance(value, str) and value.startswith("SigV2") and len(value) == 93,
            "Expected a native SigV2 wallet signature")
    raw = bytearray()
    for offset in range(5, len(value), 11):
        block = 0
        for ch in value[offset:offset+11]:
            block = block * 58 + ALPHABET.index(ch)
        require(block < 1 << 64, "Noncanonical signature encoding")
        raw.extend(block.to_bytes(8, "big"))
    c, r = int.from_bytes(raw[:32], "little"), int.from_bytes(raw[32:], "little")
    require(0 < c < ORDER and r < ORDER, "Invalid signature scalar")
    return c, r


def verify_control(proof, expected_address):
    require(isinstance(proof,dict) and set(proof)=={"address","message","signature"}, "Unexpected proof fields")
    require(proof["address"] == expected_address, "Proof belongs to a different address")
    spend, view = address_keys(expected_address)
    message = f"CATH-GENESIS-ADDRESS-CONTROL/1|{GENESIS}|{expected_address}"
    require(proof["message"] == message, "Incorrect genesis or message")
    data = message.encode("ascii")
    prefix = keccak256(DOMAIN + spend + view + b"\0" + varint(len(data)) + data)
    c, r = decode_signature(proof["signature"])
    a = point(sodium.crypto_scalarmult_ed25519_noclamp, scalar(c), spend)
    b = point(sodium.crypto_scalarmult_ed25519_base_noclamp, scalar(r)) if r else IDENTITY
    commitment = point(sodium.crypto_core_ed25519_add, a, b)
    require(commitment != IDENTITY and hash_scalar(prefix + spend + commitment) == c,
            "The native spend-key signature did not verify")


def unique_fields(pairs):
    result = {}
    for key, val in pairs:
        require(key not in result, "Duplicate proof field")
        result[key] = val
    return result


def read_proof(path):
    with path.open("rb") as handle:
        raw=handle.read(4097)
    require(len(raw) <= 4096, "Proof is too long")
    return json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique_fields)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("proof",type=Path)
    args=parser.parse_args()
    try:
        verify_control(read_proof(args.proof),FOUNDER)
    except (ValueError,OverflowError,OSError,TypeError) as error:
        parser.exit(1,f"Proof rejected: {error}\n")
    print(f"Founder address verified for CATH genesis candidate {GENESIS}")
