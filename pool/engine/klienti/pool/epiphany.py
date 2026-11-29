"""The pool announces only the full Epiphany round at the canonical tip."""
from datetime import datetime, timezone


def confirmed_epiphany(snapshot, tip):
    if (snapshot.get("anchor") != tip.block_hash or snapshot.get("height") != tip.height - 1
            or tip.height < 4 or snapshot.get("last_round_mask") != 7
            or snapshot.get("last_round_reduction") != 18):
        return None
    stamp = snapshot.get("last_round_chain_time")
    if type(stamp) is not int or not 0 <= stamp <= 253402300799:
        return None
    day = datetime.fromtimestamp(stamp, timezone.utc)
    if (day.month, day.day) != (1, 6):
        return None
    return {
        "kind": "epiphany", "height": tip.height - 1, "hash": tip.block_hash,
        "parent_median_time": stamp, "reduction": 18, "lane_mask": 7,
        "gifts": {"sha256d": "gold", "scrypt": "frankincense", "randomx": "myrrh"},
        "messages": {"cs": "Tři králové přinesli své dary.",
                     "en": "The Three Kings have brought their gifts.",
                     "de": "Die Heiligen Drei Könige haben ihre Gaben gebracht."},
    }
