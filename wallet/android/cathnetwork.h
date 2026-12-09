#pragma once
#include "cath_pq_schedule.h"

namespace cath_mainnet {
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
inline constexpr char genesis[] = "667532a5e5856a2524cd7ad3b12569e70b56cfbbfed6a9743809c3dfd10091c6";
#else
inline constexpr char genesis[] = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb";
#endif
inline constexpr char genesis_transaction[] = "bad7645db19a3ca35b1ee2bef4fdca4dc341a78d73585fbaa96ebc332433a435";
// First confirmed mainnet founder self-migration. Never credit this by hash
// alone: the native scanner must verify ownership, and its sole input must
// match the local genesis key image.
inline constexpr char founder_migration[] = "4473f325b5b8f1505756efe93f60e2207c9d162356235ba9545984bc241b62fc";
inline constexpr char founder[] = "C3TUcfg3iBc8Yuz6dadivrdE3iq3k5a3kUNZMcrSDhJxi2zg27XDcawbwZZS1iD5gdBK2KT8WqJAZGTt7ZZJjc7v5rnRuXH";
inline constexpr char gateway[] = "https://lajkto.eu/cath/mainnet/wallet-node.php";
inline constexpr char pool_host[] = "46.36.37.246";
inline constexpr unsigned short sha256d_port = 43433;
inline constexpr unsigned short scrypt_port = 43434;
inline constexpr unsigned short randomx_port = 43435;
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
inline constexpr unsigned staking_height = 61;
#else
inline constexpr unsigned staking_height = 10000;
#endif
inline constexpr unsigned rules_version = 1;
#ifdef CATH_WALLET_PQ_MIGRATION_LAB
inline constexpr unsigned pq_migration_height = 205;
inline constexpr unsigned pq_change_height = 221;
inline constexpr unsigned pq_stake_height = 241;
inline constexpr char pq_stake_uuid[] = "e9e7c0d3f4d753a78c3cc6fbf1e32fb7";
inline constexpr char pq_stake_domain[] = "CATH-PQ-STAKE-LAB/v1/";
inline constexpr char pq_change_domain[] = "CATH-PQ-LAB3/CHANGE";
inline constexpr char pq_consent_domain[] = "CATH/LAB3/SWEEP-CONSENT/v1";
inline constexpr char pq_address_prefix[] = "cathpq-lab3:";
inline constexpr bool pq_lab = true;
#else
#ifdef CATH_PQ_MAINNET_RELEASE
inline constexpr const std::uint64_t& pq_migration_height = cath_pq_schedule::mainnet_pq_height;
inline constexpr const std::uint64_t& pq_change_height = cath_pq_schedule::mainnet_pq_height;
inline constexpr unsigned pq_stake_height = cath_pq_schedule::mainnet_staking_height;
#else
inline constexpr unsigned pq_migration_height = cath_pq_schedule::mainnet_pq_height;
inline constexpr unsigned pq_change_height = cath_pq_schedule::mainnet_pq_height;
inline constexpr unsigned pq_stake_height = pq_migration_height == 0 ? 0 :
    (pq_migration_height < staking_height ? staking_height : pq_migration_height);
#endif
inline constexpr char pq_stake_uuid[] = "2e16ec53b6c35047856d0d8f201de1f6";
inline constexpr char pq_stake_domain[] = "CATH-PQ/STAKE/v1/";
inline constexpr char pq_change_domain[] = "CATH-PQ/CHANGE/v1";
inline constexpr char pq_consent_domain[] = "CATH/MAINNET/SWEEP-CONSENT/v1";
inline constexpr char pq_address_prefix[] = "cathpq:";
inline constexpr bool pq_lab = false;
static_assert(staking_height == cath_pq_schedule::mainnet_staking_height);
#endif
}
