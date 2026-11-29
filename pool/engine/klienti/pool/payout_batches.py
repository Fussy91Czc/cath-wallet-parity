"""Settle whole miner balances within the native wallet's fee-subtraction output limit."""
import json

# The native wallet permits 15 destinations when deducting the network fee from one of them.
MINERS_PER_PAYMENT = 14
BATCH_FORMAT = "cath-native-miner-batches-v1"
RAW_FORMAT = "cath-native-raw-v1"


def prepare_payout(wallet, destinations, operator, gross_fee):
    miners = [(addr, amount) for addr, amount in destinations.items() if addr != operator]
    if len(miners) <= MINERS_PER_PAYMENT:
        return wallet.prepare(destinations, operator, gross_fee)

    count = (len(miners) + MINERS_PER_PAYMENT - 1) // MINERS_PER_PAYMENT
    share, remainder = divmod(gross_fee, count)
    if share <= 0:
        raise ValueError("Insufficient pool commission for native payments")
    # Any mining balance earned by the operator is paid in full in the first part.
    operator_mining = destinations[operator] - gross_fee
    parts = []
    for index, first in enumerate(range(0, len(miners), MINERS_PER_PAYMENT)):
        commission = share + int(index < remainder)
        amounts = dict(miners[first:first + MINERS_PER_PAYMENT])
        amounts[operator] = commission + (operator_mining if index == 0 else 0)
        parts.append(dict(destinations=amounts, commission_atoms=commission, payment=None))
    first = parts[0]
    first["payment"] = wallet.prepare(first["destinations"], operator, first["commission_atoms"])
    return dict(format=BATCH_FORMAT, operator=operator, parts=parts)


def confirmed_or_relay(wallet, payment):
    if not isinstance(payment, dict) or payment.get("format") != RAW_FORMAT or not payment.get("signed"):
        raise ValueError("Missing original native signed payment")
    confirmed = True
    for txid, raw in payment["signed"]:
        state = wallet.transaction_state(txid)
        if state != "confirmed":
            confirmed = False
            if state == "unknown":
                wallet.relay(txid, raw)
    return confirmed


def settle_native(book, anchor, wallet, saved):
    if not isinstance(saved, dict) or saved.get("format") != BATCH_FORMAT:
        return confirmed_or_relay(wallet, saved)
    if not saved["parts"]:
        raise ValueError("Empty native payout batch")
    for index, part in enumerate(saved["parts"]):
        payment = part["payment"]
        if payment is None:
            # A later part can use confirmed change. Journal its exact bytes before broadcasting.
            prepared=wallet.prepare(part["destinations"],saved["operator"],part["commission_atoms"])
            with book.write():
                journal = json.loads(book.db.execute(
                    "SELECT txs FROM rounds WHERE anchor=?", (anchor,)).fetchone()[0])
                current=journal["parts"][index]
                if current["destinations"]!=part["destinations"] or current["commission_atoms"]!=part["commission_atoms"]:
                    raise ValueError("Payout part changed while signing")
                if current["payment"] is None:
                    current["payment"]=prepared
                    book.db.execute("UPDATE rounds SET txs=? WHERE anchor=?", (json.dumps(journal), anchor))
                payment=current["payment"]
        if not confirmed_or_relay(wallet, payment):
            return False
    return True
