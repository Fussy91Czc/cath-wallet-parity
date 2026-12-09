#pragma once
#include <QByteArray>
#include <QString>
#include <QtTypes>
class QIODevice;

namespace cath_chain_snapshot {
constexpr quint64 MaxPayload = 2ULL * 1024 * 1024 * 1024;
struct Manifest {
    QByteArray genesis;
    QByteArray tip;
    QByteArray digest;
    quint64 height = 0;
    quint64 bytes = 0;
};
// Export a consistent compact copy from the app-owned LMDB path. Only the
// canonical chain file is written; transient databases are scrubbed and re-compacted.
bool writeSnapshot(const QString &ownedLmdb, const QString &privateScratch,
                   const QByteArray &expectedGenesis, QIODevice &output,
                   Manifest &out, QString &error);
// Transport consistency only; no LMDB data is parsed.
bool checkTransport(QIODevice &input, const QByteArray &expectedGenesis,
                    Manifest &out, QString &error);
// This validates a transport, not consensus. Writes a fixed-name isolated
// quarantine file atomically, never a live node path, and never opens imported LMDB.
bool stageSnapshot(QIODevice &input, const QString &privateQuarantine,
                   const QByteArray &expectedGenesis, Manifest &out, QString &error);
}
