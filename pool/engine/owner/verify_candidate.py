"""Verify the native CATH genesis candidate from the founder's public address."""
import argparse
import ctypes
import ctypes.util
import json
from pathlib import Path

ALPHABET = '123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz'
ORDER = 2**252 + 27742317777372353535851937790883648493
AMOUNT = 150_000_000 * 100_000_000
NONCE = 328003
UNLOCK_HEIGHT = 60
DOMAIN = b'Catholic Coin CATH founder genesis tx v1|'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def library(name):
    path = ctypes.util.find_library(name)
    if not path:
        raise RuntimeError(f'{name} shared library is required')
    return ctypes.CDLL(path)


nettle = library('nettle')
nettle.nettle_sha3_permute.argtypes = [ctypes.c_void_p]
nettle.nettle_sha3_permute.restype = None
sodium = library('sodium')
require(sodium.sodium_init() >= 0, 'Cannot initialize libsodium')
sodium.crypto_core_ed25519_is_valid_point.argtypes = [ctypes.c_void_p]


def keccak256(message):
    rate = 136
    data = bytearray(message)
    data.append(1)
    data.extend(bytes(-len(data) % rate))
    data[-1] |= 0x80
    state = (ctypes.c_uint64 * 25)()
    for offset in range(0, len(data), rate):
        for lane in range(rate // 8):
            start = offset + lane * 8
            state[lane] ^= int.from_bytes(data[start:start+8], 'little')
        nettle.nettle_sha3_permute(state)
    return b''.join(state[i].to_bytes(8, 'little') for i in range(4))


def varint(value):
    buf = bytearray()
    while value >= 128:
        buf.append((value & 127) | 128)
        value >>= 7
    buf.append(value)
    return bytes(buf)


def wallet_address(address):
    require(len(address) == 95, 'Expected a primary CATH address')
    raw = bytearray()
    for offset in range(0, len(address), 11):
        chunk = address[offset:offset+11]
        value = 0
        for ch in chunk:
            value = value * 58 + ALPHABET.index(ch)
        raw.extend(value.to_bytes(8 if len(chunk) == 11 else 5, 'big'))
    require(raw[0] in (66,68) and keccak256(raw[:-4])[:4] == raw[-4:], 'Wrong prefix or checksum')
    spend, view = bytes(raw[1:33]), bytes(raw[33:65])
    require(all(sodium.crypto_core_ed25519_is_valid_point(k) for k in (spend, view)), 'Invalid public point')
    return raw[0],spend,view


def address_keys(address):
    prefix,spend,view=wallet_address(address)
    require(prefix==66,'Expected a primary CATH address')
    return spend,view


def scalar(value):
    return (value % ORDER).to_bytes(32, 'little')


def hash_scalar(value):
    return int.from_bytes(keccak256(value), 'little') % ORDER


def point(fn, *args):
    result = ctypes.create_string_buffer(32)
    fn.argtypes = [ctypes.c_void_p] * (1 + len(args))
    require(fn(result, *args) == 0, 'Point operation failed')
    return result.raw


def verify(report, address):
    require(keccak256(b'').hex() == 'c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470',
            'Keccak self-test failed')
    require(report['address'] == address, 'Founder address differs from the supplied original')
    spend, view = address_keys(address)
    public_scalar = hash_scalar(DOMAIN + address.encode('ascii'))
    tx_key = point(sodium.crypto_scalarmult_ed25519_base_noclamp, scalar(public_scalar))
    derivation = point(sodium.crypto_scalarmult_ed25519_noclamp, scalar(8 * public_scalar), view)
    offset = point(sodium.crypto_scalarmult_ed25519_base_noclamp, scalar(hash_scalar(derivation + varint(0))))
    output = point(sodium.crypto_core_ed25519_add, spend, offset)
    # Version 1 coinbase: height 0 input, one standard output and one transaction public key.
    extra = bytes([1]) + tx_key
    tx = (varint(1) + varint(UNLOCK_HEIGHT) + bytes([1, 255, 0, 1]) + varint(AMOUNT)
          + bytes([2]) + output + varint(len(extra)) + extra)
    tx_hash = keccak256(tx)
    # Block 0: v1.0, timestamp zero, null parent, little-endian nonce, one transaction.
    hashing_blob = bytes([1, 0, 0]) + bytes(32) + NONCE.to_bytes(4, 'little') + tx_hash + varint(1)
    block_hash = keccak256(varint(len(hashing_blob)) + hashing_blob)
    expected = dict(amount_atoms=AMOUNT, output_key=output.hex(), tx_public_key=tx_key.hex(),
                    tx_hash=tx_hash.hex(), genesis_tx=tx.hex(), unlock_height=UNLOCK_HEIGHT,
                    nonce=NONCE, major=1, minor=0, timestamp=0, genesis_hash=block_hash.hex())
    for field, value in expected.items():
        require(report[field] == value, f'Mismatch in {field}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('address', help='Original public address supplied by the founder')
    options = parser.parse_args()
    verify(json.loads(options.manifest.read_text()), options.address)
    print('OK: recipient, amount, unlock height, full coinbase, transaction ID and genesis block hash')
