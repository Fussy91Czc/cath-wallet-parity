#pragma once
#include <cstdint>

namespace cath_pq_schedule {
constexpr std::uint64_t mainnet_staking_height = 10000;
// Zero is a dormant integration candidate, not an activation schedule.
// Production activation requires a shared, reviewed consensus transition.
#ifdef CATH_PQ_MAINNET_RELEASE
// The same immutable source-linked schedule is required in every production
// executable and wallet. Only this object needs rebuilding at cutover.
extern const std::uint64_t mainnet_pq_height;
#else
constexpr std::uint64_t mainnet_pq_height = 0;
#endif
constexpr std::uint8_t protocol_version = 17;

constexpr bool active(std::uint64_t activation, std::uint64_t height, std::uint8_t version)
{
    return activation != 0 && height >= activation && version == protocol_version;
}

// Public PQ rules may operate under the existing pre-staking version 16
// or the original staking version 17. The hard fork for staking is unchanged.
// Only a source-committed activation height can make these rules active.
constexpr bool public_active(std::uint64_t activation, std::uint64_t height, std::uint8_t version,
                             std::uint64_t staking_height = mainnet_staking_height)
{
    return activation != 0 && height >= activation &&
           version == (height < staking_height ? 16 : protocol_version);
}

static_assert(mainnet_staking_height == 10000);
#ifndef CATH_PQ_MAINNET_RELEASE
static_assert(mainnet_pq_height == 0, "Dormant integration only");
static_assert(!public_active(mainnet_pq_height,UINT64_MAX,17));
#endif
static_assert(!public_active(205,204,16));
static_assert(public_active(205,205,16));
static_assert(public_active(205,9999,16));
static_assert(!public_active(205,9999,17));
static_assert(!public_active(205,10000,16));
static_assert(public_active(205,10000,17));
static_assert(!public_active(205,10000,18));
static_assert(!active(241,240,17));
static_assert(!active(241,241,16));
static_assert(active(241,241,17));
static_assert(!active(241,241,18));
}
