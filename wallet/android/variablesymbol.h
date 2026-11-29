#pragma once
#include <QByteArray>
#include <QString>

namespace cath_vs {
// LKCT's eight-byte invoice identifier stores the length so leading zeros survive.
inline QString encode(const QString &digits)
{
    if (digits.isEmpty() || digits.size() > 10)
        return {};
    QByteArray raw(8, char(0xff));
    raw[0] = 'V';
    raw[1] = 'S';
    raw[2] = char(digits.size());
    for (qsizetype i = 0; i < digits.size(); ++i) {
        const int digit = int(digits.at(i).unicode()) - '0';
        if (digit < 0 || digit > 9)
            return {};
        const int slot = 3 + int(i / 2);
        raw[slot] = i % 2 == 0 ? char((digit << 4) | 0x0f)
                               : char((uchar(raw.at(slot)) & 0xf0) | digit);
    }
    return QString::fromLatin1(raw.toHex());
}

inline QString decode(QString id)
{
    if (id.size() == 64 && id.mid(16) == QString(48, QLatin1Char('0')))
        id.truncate(16);
    if (id.size() != 16)
        return {};
    const QByteArray raw = QByteArray::fromHex(id.toLatin1());
    if (raw.size() != 8 || !raw.startsWith("VS"))
        return {};
    const int length = uchar(raw.at(2));
    if (length < 1 || length > 10)
        return {};
    QString result;
    for (int i = 0; i < length; ++i) {
        const int byte = uchar(raw.at(3 + i / 2));
        const int digit = i % 2 == 0 ? byte >> 4 : byte & 0x0f;
        if (digit > 9)
            return {};
        result += QChar(ushort('0' + digit));
    }
    return encode(result).compare(id, Qt::CaseInsensitive) == 0 ? result : QString();
}
}
