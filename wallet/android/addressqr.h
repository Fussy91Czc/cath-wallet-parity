#pragma once
#include <QImage>
#include <QString>
#include <QUrl>

namespace cath_qr {
bool addressShape(const QString &address);
QImage encode(const QString &address);
QString decode(const QImage &image);
QString decodeFile(const QUrl &file);
}
