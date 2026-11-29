#pragma once

#include <QRegularExpression>
#include <QString>

namespace LkctAmount
{
inline QString groupInteger(QString value)
{
    QString out;
    out.reserve(value.size() + value.size() / 3);
    const int first = value.size() % 3;
    int pos = 0;
    if (first > 0) {
        out += value.left(first);
        pos = first;
    }
    while (pos < value.size()) {
        if (!out.isEmpty())
            out += QLatin1Char(' ');
        out += value.mid(pos, 3);
        pos += 3;
    }
    return out;
}

inline QString groupFraction(const QString &value)
{
    QStringList groups;
    for (int pos = 0; pos < value.size(); pos += 3)
        groups.push_back(value.mid(pos, 3));

    while (!groups.isEmpty()) {
        bool allZero = true;
        const QString &last = groups.constLast();
        for (const QChar ch : last) {
            if (ch != QLatin1Char('0')) {
                allZero = false;
                break;
            }
        }
        if (!allZero)
            break;
        groups.removeLast();
    }

    return groups.join(QLatin1Char(' '));
}

// Input must be the canonical wallet display form using '.' and 8 LKCT decimals.
// This function is presentation-only.
inline QString formatCanonical(const QString &canonical, bool czech)
{
    QString s = canonical.trimmed();
    static const QRegularExpression pattern(
        QStringLiteral("^([+-]?)(\\d+)(?:\\.(\\d+))?$"));
    const auto match = pattern.match(s);
    if (!match.hasMatch())
        return canonical;

    QString sign = match.captured(1);
    QString integer = match.captured(2);
    QString fraction = match.captured(3);

    while (integer.size() > 1 && integer.startsWith(QLatin1Char('0')))
        integer.remove(0, 1);
    const QString groupedFraction = groupFraction(fraction);

    QString result = sign + groupInteger(integer);
    if (!groupedFraction.isEmpty()) {
        result += czech ? QLatin1Char(',') : QLatin1Char('.');
        result += groupedFraction;
    }
    return result;
}

// User input may use Czech comma or English dot, and may contain visual
// grouping spaces copied from the balance display. The returned value is
// always canonical ASCII for Wallet::amountFromString().
inline QString normalizeInput(QString input, bool *ok = nullptr)
{
    input = input.trimmed();
    input.replace(QChar(0x00A0), QLatin1Char(' '));
    input.replace(QChar(0x202F), QLatin1Char(' '));
    input.remove(QLatin1Char(' '));

    const int commaCount = input.count(QLatin1Char(','));
    const int dotCount = input.count(QLatin1Char('.'));
    bool valid = !(commaCount > 1 || dotCount > 1 || (commaCount > 0 && dotCount > 0));

    if (valid && commaCount == 1)
        input.replace(QLatin1Char(','), QLatin1Char('.'));

    if (valid && input.startsWith(QLatin1Char('.')))
        input.prepend(QLatin1Char('0'));

    static const QRegularExpression canonicalPattern(
        QStringLiteral("^\\d+(?:\\.\\d{1,8})?$"));
    valid = valid && canonicalPattern.match(input).hasMatch();

    if (ok)
        *ok = valid;
    return valid ? input : QString();
}
}
