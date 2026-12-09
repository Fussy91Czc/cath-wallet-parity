#pragma once
#include "cathnetwork.h"
#include <QJsonObject>
#include <QString>

namespace cath_pq_policy {
// A missing, negative, fractional or string-valued RPC height is never
// a valid consensus height. Do not compare the -1 sentinel as unsigned.
inline qint64 height(const QJsonObject &p, const char *key)
{
    const auto v=p.value(QLatin1String(key));
    if(!v.isDouble())return -1;
    const auto n=v.toInteger(-1);
    return n>=0?n:-1;
}
inline bool active(const QJsonObject &p)
{
    // A daemon cannot activate a dormant client by claiming height zero.
    return cath_mainnet::pq_migration_height > 0 && cath_mainnet::pq_change_height > 0 &&
        p.value("status").toString()=="OK" &&
        p.value("untrusted").isBool() && !p.value("untrusted").toBool() &&
        p.value("schema_version").toInteger(-1)==2 &&
        p.value("genesis").toString()==QLatin1String(cath_mainnet::genesis) &&
        p.value("amounts_public").isBool() && p.value("amounts_public").toBool() &&
        p.value("pq_spend_active").isBool() && p.value("pq_spend_active").toBool() &&
        p.value("migration_active").isBool() && p.value("migration_active").toBool() &&
        p.value("pq_change_active").isBool() && p.value("pq_change_active").toBool() &&
        height(p,"migration_activation_height") == qint64(cath_mainnet::pq_migration_height) &&
        height(p,"pq_change_activation_height") == qint64(cath_mainnet::pq_change_height) &&
        height(p,"next_block_height") >= qint64(cath_mainnet::pq_migration_height) &&
        height(p,"next_block_height") >= qint64(cath_mainnet::pq_change_height);
}
inline bool stakeActive(const QJsonObject &p)
{
    if (!active(p) || cath_mainnet::pq_stake_height == 0 ||
        height(p,"next_block_height") < qint64(cath_mainnet::pq_stake_height)) return false;
#ifdef CATH_WALLET_PQ_STAKE_LAB
    // Compatibility only for the historical isolated LAB3 fixture.
    if (!p.contains("pq_stake_active") && !p.contains("pq_stake_activation_height")) return true;
#endif
    return p.value("pq_stake_active").isBool() && p.value("pq_stake_active").toBool() &&
        height(p,"pq_stake_activation_height") == qint64(cath_mainnet::pq_stake_height);
}
}
