"""Compact unsigned proof-of-work targets for classic CATH mining headers."""


def compact(target: int) -> int:
    if not 0 < target < 1 << 256:
        raise ValueError("target must be a positive 256-bit integer")
    size = (target.bit_length() + 7) // 8
    coefficient = target << (8 * (3 - size)) if size <= 3 else target >> (8 * (size - 3))
    if coefficient & 0x800000:
        coefficient >>= 8
        size += 1
    return (size << 24) | coefficient


def target_from_bits(bits: int) -> int:
    if not 0 <= bits < 1 << 32 or bits & 0x800000:
        raise ValueError("invalid compact target")
    size = bits >> 24
    coefficient = bits & 0x7FFFFF
    target = coefficient >> (8 * (3 - size)) if size <= 3 else coefficient << (8 * (size - 3))
    if not 0 < target < 1 << 256 or compact(target) != bits:
        raise ValueError("non-canonical compact target")
    return target
