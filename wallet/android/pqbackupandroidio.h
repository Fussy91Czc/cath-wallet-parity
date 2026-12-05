#pragma once
#include <QByteArray>
#include <QUrl>
#include <optional>

namespace cath_pq_backup {
bool exportAndroidNewDocument(const QUrl &destination, const QByteArray &encrypted);
std::optional<QByteArray> readAndroidDocument(const QUrl &source, qsizetype maxBytes);
}
