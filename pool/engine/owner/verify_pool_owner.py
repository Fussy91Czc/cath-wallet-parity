"""Offline verification of an operator's native CATH spend-key signature."""
import json
from pathlib import Path
import sys
from verify_candidate import address_keys, hash_scalar, keccak256, point, require, scalar, sodium, varint
from verify_genesis_proof import decode_signature, DOMAIN, IDENTITY

GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
RECIPIENT = "C46Lpc1JLGgizomj3pQxaKjB7yUL2j3fKTZMmBME5m4uHAr9Mteo4ca8jNoxSwx8p9MsygNY5yfnhfBnuEGvJmfyBZU5444"


def message(address):
    return (f"CATH-POOL-PAYOUT-OWNER/1|{GENESIS}|{address}|payout-only|"
            f"commission={RECIPIENT}|shared_bps=100|solo_bps=200")


def verify(proof):
    address=proof["address"]
    require(proof["format"]=="CATH-POOL-PAYOUT-OWNER-1" and proof["genesis"]==GENESIS
            and proof["network"]=="cath-htp-mainnet" and proof["purpose"]=="payout-only"
            and proof["commission_recipient"]==RECIPIENT and address!=RECIPIENT
            and proof["shared_bps"]==100 and proof["solo_bps"]==200,"Wrong CATH payout identity or fees")
    address_keys(RECIPIENT)
    require(proof["message"]==message(address), "Wrong ownership message")
    verify_spend(address,proof["message"],proof["signature"])
    return address


def verify_spend(address,signed_message,signature):
    spend,view=address_keys(address)
    payload=signed_message.encode("utf-8")
    prefix=keccak256(DOMAIN+spend+view+b"\0"+varint(len(payload))+payload)
    c,r=decode_signature(signature)
    ca=point(sodium.crypto_scalarmult_ed25519_noclamp,scalar(c),spend)
    rb=point(sodium.crypto_scalarmult_ed25519_base_noclamp,scalar(r)) if r else IDENTITY
    comm=point(sodium.crypto_core_ed25519_add,ca,rb)
    require(comm!=IDENTITY and hash_scalar(prefix+spend+comm)==c,"Invalid signature from the pool spend key")


if __name__=="__main__":
    print(verify(json.loads(Path(sys.argv[1]).read_text())))
