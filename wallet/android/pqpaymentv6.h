#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace cath_pq_payment {
// The caller verifies the outpoint, its owner, amount and maturity on the
// canonical LAB3 chain, and obtains consent for this exact review.
struct Review {
    QByteArray genesis, prevTx, owner, recipient; // Raw 32-byte digests.
    quint32 prevIndex = 0;
    quint64 inputAmount = 0, recipientAmount = 0, changeAmount = 0, fee = 0;
};
struct Signed {
    QByteArray txid, wire; // Binary native transaction ID and canonical transaction.
};

std::optional<Signed> signEnvelope(QByteArrayView envelope, const QString &recoveryCode, const Review &review);
// Exact v6 serialized weight, including ML-DSA witness and null RingCT base.
quint64 serializedWeight(const Review &review);
// Revalidate a pending, already signed transaction without access to the backup.
bool verify(const Review &review, const Signed &payment);
}
