"""Transparent payments for the isolated CATH payment development network."""
from base64 import b32decode, b32encode
from binascii import Error as Base32Error
from dataclasses import dataclass
from hashlib import sha256
from hmac import compare_digest
import json
import re

MAX_ATOMS = (1 << 64) - 1
MAX_ITEMS = 8
MAX_TRANSFERS = 24
ADDRESS = re.compile(r"ctd1[a-z2-7]{52}[0-9a-f]{8}")
OUTPOINT = re.compile(r"[0-9a-f]{64}:[0-7]")
SIGNATURE = re.compile(r"[0-9a-f]{128}")


class InvalidPayment(ValueError):
    pass


def canonical(value) -> bytes:
    return json.dumps(value, ensure_ascii=True, separators=(",", ":")).encode("ascii")


def payment_hash(domain: str, value) -> str:
    return sha256(canonical([domain, value])).hexdigest()


def address_for(chain_id: str, public_key: bytes) -> str:
    if len(public_key) != 32:
        raise InvalidPayment("expected a 32-byte Ed25519 key")
    body = b32encode(public_key).decode("ascii").rstrip("=").lower()
    check = payment_hash("CATH-dev-address-v1", [chain_id, body])[:8]
    return "ctd1" + body + check


def address_key(chain_id: str, address: str) -> bytes:
    if type(address) is not str or not ADDRESS.fullmatch(address):
        raise InvalidPayment("invalid CATH development address")
    try:
        key = b32decode(address[4:56].upper() + "====")
    except Base32Error as error:
        raise InvalidPayment("invalid CATH development address") from error
    if not compare_digest(address_for(chain_id, key), address):
        raise InvalidPayment("address checksum or development network mismatch")
    return key


def valid_amount(atoms: int, *, minimum: int = 1) -> bool:
    return type(atoms) is int and minimum <= atoms <= MAX_ATOMS


@dataclass(frozen=True)
class Output:
    address: str
    atoms: int


@dataclass(frozen=True)
class Transfer:
    inputs: tuple[str, ...]
    outputs: tuple[Output, ...]
    fee_atoms: int
    signatures: tuple[str, ...]

    def body(self) -> list:
        return [self.inputs, [[out.address, out.atoms] for out in self.outputs], self.fee_atoms]

    def signed_data(self, chain_id: str) -> bytes:
        return canonical(["CATH-dev-transfer-sign-v1", chain_id, self.body()])

    def transaction_id(self, chain_id: str) -> str:
        return payment_hash("CATH-dev-transfer-id-v1", [chain_id, self.body(), self.signatures])


@dataclass(frozen=True)
class PaymentBlock:
    recipient: str
    transfers: tuple[Transfer, ...] = ()

    def commitment(self) -> str:
        return payment_hash("CATH-dev-payment-block-v1", [
            self.recipient,
            [[transfer.body(), transfer.signatures] for transfer in self.transfers],
        ])


def check_transfer_shape(transfer: Transfer) -> None:
    inputs, outputs, signatures = transfer.inputs, transfer.outputs, transfer.signatures
    if (type(inputs) is not tuple or not 1 <= len(inputs) <= MAX_ITEMS or
            any(type(item) is not str or not OUTPOINT.fullmatch(item) for item in inputs)):
        raise InvalidPayment("invalid transfer inputs")
    if len(inputs) != len(set(inputs)):
        raise InvalidPayment("duplicate transfer input")
    if (type(outputs) is not tuple or not 1 <= len(outputs) <= MAX_ITEMS or
            any(type(out) is not Output or not valid_amount(out.atoms) or
                type(out.address) is not str or not ADDRESS.fullmatch(out.address) for out in outputs)):
        raise InvalidPayment("invalid transfer outputs")
    if not valid_amount(transfer.fee_atoms, minimum=0):
        raise InvalidPayment("invalid transfer fee")
    if (type(signatures) is not tuple or len(signatures) != len(inputs) or
            any(type(item) is not str or not SIGNATURE.fullmatch(item) for item in signatures)):
        raise InvalidPayment("invalid transfer signatures")


def check_payment_shape(block: PaymentBlock) -> None:
    if (type(block) is not PaymentBlock or type(block.recipient) is not str or
            not ADDRESS.fullmatch(block.recipient) or type(block.transfers) is not tuple or
            len(block.transfers) > MAX_TRANSFERS):
        raise InvalidPayment("invalid payment block")
    for transfer in block.transfers:
        if type(transfer) is not Transfer:
            raise InvalidPayment("invalid transfer")
        check_transfer_shape(transfer)


def decode_payment(value: object) -> PaymentBlock:
    if type(value) is not dict or value.keys() != {"recipient", "transfers"}:
        raise InvalidPayment("invalid payment fields")
    rows = value["transfers"]
    if type(rows) is not list or len(rows) > MAX_TRANSFERS:
        raise InvalidPayment("too many transfers")
    transfers = []
    for row in rows:
        if type(row) is not dict or row.keys() != {"inputs", "outputs", "fee_atoms", "signatures"}:
            raise InvalidPayment("invalid transfer fields")
        items = row["inputs"], row["outputs"], row["signatures"]
        if any(type(item) is not list or not 1 <= len(item) <= MAX_ITEMS for item in items):
            raise InvalidPayment("invalid transfer list")
        if any(type(out) is not dict or out.keys() != {"address", "atoms"} for out in row["outputs"]):
            raise InvalidPayment("invalid output fields")
        transfers.append(Transfer(tuple(row["inputs"]), tuple(Output(**out) for out in row["outputs"]),
                                  row["fee_atoms"], tuple(row["signatures"])))
    block = PaymentBlock(value["recipient"], tuple(transfers))
    check_payment_shape(block)
    return block


def sign_transfer(chain_id: str, inputs: tuple[str, ...], outputs: tuple[Output, ...],
                  fee_atoms: int, keys: tuple) -> Transfer:
    if len(keys) != len(inputs):
        raise InvalidPayment("expected one key for each input")
    draft = Transfer(inputs, outputs, fee_atoms, ("0" * 128,) * len(inputs))
    check_transfer_shape(draft)
    message = draft.signed_data(chain_id)
    return Transfer(inputs, outputs, fee_atoms, tuple(key.sign(message).hex() for key in keys))


def verify_signature(key: bytes, signature: str, message: bytes) -> None:
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

    try:
        Ed25519PublicKey.from_public_bytes(key).verify(bytes.fromhex(signature), message)
    except (InvalidSignature, ValueError) as error:
        raise InvalidPayment("transfer signature does not authorize this output") from error
