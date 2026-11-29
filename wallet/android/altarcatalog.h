#pragma once

#include <array>
#include <string_view>

namespace cath_altar {
inline constexpr char recipient[] = "C46Lpc1JLGgizomj3pQxaKjB7yUL2j3fKTZMmBME5m4uHAr9Mteo4ca8jNoxSwx8p9MsygNY5yfnhfBnuEGvJmfyBZU5444";

struct Offering {
    std::string_view id;
    int price;
    const char *symbol;
};

inline constexpr std::array<Offering, 5> offerings{{
    {"blessing", 2, "11001"},
    {"sermon", 3, "11002"},
    {"cleansing", 5, "11003"},
    {"redemption", 10, "11004"},
    {"candle", 1, "11005"},
}};

constexpr const Offering *find(std::string_view id)
{
    for (const auto &offering : offerings) {
        if (offering.id == id)
            return &offering;
    }
    return nullptr;
}
}
