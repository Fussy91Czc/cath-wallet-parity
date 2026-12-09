#pragma once
#include "router.h"
#include <QDataStream>
#include <QIODevice>

// Synthetic review state only. No signing, wallet RPC, transaction or relay API.
namespace {
struct Snapshot {
    QByteArray network;
    QString wallet, inputsRevision, policyRevision;
    quint64 classicSpendable = 0, pqInput = 0, classicFee = 0, pqFee = 0;
    bool verified = false, publicPqAllowed = false;
};

struct Request { QString recipient, amountText, ownPq; };

bool conserves(const Pick &p, quint64 requested, const Snapshot &s)
{
    const auto max = std::numeric_limits<quint64>::max();
    if (!p.review || !requested || p.c > max - p.p || p.c + p.p != requested)
        return false;
    if (p.c) {
        if (p.feeC != s.classicFee || p.c > s.classicSpendable ||
            p.feeC > s.classicSpendable - p.c) return false;
    } else if (p.feeC) return false;
    if (p.p) {
        if (!s.publicPqAllowed || !p.feeP || p.feeP != s.pqFee ||
            p.p >= s.pqInput || p.feeP >= s.pqInput - p.p) return false;
    } else if (p.feeP) return false;
    if (p.feeC > max - p.feeP || requested > max - p.feeC - p.feeP)
        return false;
    if (p.split) return !p.atomic && p.c && p.p;
    return p.atomic && ((p.rail == Rail::classic && p.c && !p.p) ||
                        (p.rail == Rail::pq && p.p && !p.c));
}

QByteArray binding(const Request &r, const Snapshot &s)
{
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << r.recipient << r.amountText << r.ownPq << s.network << s.wallet
        << s.inputsRevision << s.policyRevision << s.classicSpendable
        << s.pqInput << s.classicFee << s.pqFee << s.verified << s.publicPqAllowed;
    return bytes;
}

struct ReviewQuote {
    QString id, classicRecipient, pqRecipient;
    Pick pick;
    quint64 requested = 0, createdMs = 0, expiresMs = 0;
};

class ReviewSession {
public:
    void setEnabled(bool value) { enabled = value; cancel(); }
    void cancel() { active.reset(); currentBinding.clear(); consumed = false; }
    bool isEnabled() const { return enabled; }

    std::optional<ReviewQuote> prepare(
        const Request &r, const Snapshot &s, quint64 nowMs,
        const std::function<bool(const QString &)> &validator,
        const std::optional<VerifiedPair> &pair = {})
    {
        cancel();
        constexpr quint64 lifetimeMs = 30000;
        const auto max = std::numeric_limits<quint64>::max();
        if (!enabled || !s.verified || s.network != genesis || s.wallet.isEmpty() ||
            s.inputsRevision.isEmpty() || s.policyRevision.isEmpty() ||
            nowMs > max - lifetimeMs || serial == max) return {};
        const auto parsed = amount(r.amountText);
        if (!parsed || !*parsed) return {};
        const auto p = quote(r.recipient, r.amountText, r.ownPq,
                             s.classicSpendable, s.pqInput, s.classicFee,
                             s.pqFee, validator, pair);
        if (!conserves(p, *parsed, s)) return {};
        if (p.p && (strictHex(r.ownPq, 32).size() != 32 ||
                    strictHex(r.ownPq, 32) == QByteArray(32, '\0'))) return {};
        ReviewQuote result;
        result.pick = p;
        result.requested = *parsed;
        result.createdMs = nowMs;
        result.expiresMs = nowMs + lifetimeMs;
        result.classicRecipient = p.c ? (p.split ? pair->classic : r.recipient) : QString();
        result.pqRecipient = p.p ? (p.split ? pair->pq : r.recipient) : QString();
        currentBinding = binding(r, s);
        QByteArray identity = currentBinding;
        QDataStream out(&identity, QIODevice::Append);
        out.setVersion(QDataStream::Qt_6_0);
        out << ++serial << result.createdMs << result.expiresMs
            << result.classicRecipient << result.pqRecipient
            << p.c << p.p << p.feeC << p.feeP << p.split << p.atomic;
        result.id = QString::fromLatin1(QCryptographicHash::hash(
            identity, QCryptographicHash::Sha256).toHex());
        active = result;
        return result;
    }

    bool current(const QString &id, const Request &r, const Snapshot &s,
                 quint64 nowMs) const
    {
        return enabled && active && !consumed && id == active->id &&
            nowMs >= active->createdMs && nowMs < active->expiresMs &&
            binding(r, s) == currentBinding && conserves(active->pick, active->requested, s);
    }

    bool acknowledge(const QString &id, const Request &r, const Snapshot &s,
                     quint64 nowMs)
    {
        if (!current(id, r, s, nowMs)) { cancel(); return false; }
        consumed = true;
        return true; // Only acknowledges this synthetic display; never authorizes spending.
    }

private:
    bool enabled = false, consumed = false;
    quint64 serial = 0;
    QByteArray currentBinding;
    std::optional<ReviewQuote> active;
};
}
