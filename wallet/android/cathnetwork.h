#pragma once

namespace cath_mainnet {
inline constexpr char genesis[] = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb";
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
inline constexpr unsigned staking_height = 10000;
inline constexpr unsigned rules_version = 1;
}
