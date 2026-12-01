#pragma once
#include <QRegularExpression>
#include <QString>
#include <QVersionNumber>
namespace cath_release {
enum class Channel { Unsupported, Android, Windows, AppImage, Ubuntu22, Debian13, Debian11 };
inline QRegularExpression pattern(Channel channel) {
    const QString v = QStringLiteral(R"(([0-9]{1,4}\.[0-9]{1,4}\.[0-9]{1,4}))");
    QString n;
    switch (channel) {
    case Channel::Android: n = QStringLiteral(R"(CATH-Wallet-Android-arm64-%1\.apk)").arg(v); break;
    case Channel::Windows: n = QStringLiteral(R"(CATH-Wallet-%1-Windows-x64\.zip)").arg(v); break;
    case Channel::AppImage: n = QStringLiteral(R"(CATH-Wallet-%1-Linux-x86_64\.AppImage)").arg(v); break;
    case Channel::Ubuntu22: n = QStringLiteral(R"(CATH-Wallet-%1-Ubuntu22\.04-amd64\.deb)").arg(v); break;
    case Channel::Debian13: n = QStringLiteral(R"(CATH-Wallet-%1-Debian13-amd64\.deb)").arg(v); break;
    case Channel::Debian11: n = QStringLiteral(R"(CATH-Wallet-%1-Linux-Legacy-Debian11-x86_64\.tar\.gz)").arg(v); break;
    default: return {};
    }
    return QRegularExpression(QStringLiteral(R"((?:^|[\s<])href\s*=\s*["'](?:https://lajkto\.eu)?(/cath/downloads/%1)["'])").arg(n));
}
struct Release { QVersionNumber version; QString path; };
inline Release latest(const QRegularExpression &pattern, const QString &html) {
    Release result;
    if (pattern.pattern().isEmpty() || !pattern.isValid()) return result;
    auto matches = pattern.globalMatch(html);
    while (matches.hasNext()) {
        const auto m = matches.next();
        const auto v = QVersionNumber::fromString(m.captured(2));
        if (v.isNull() || v.toString() != m.captured(2)) continue;
        if (result.version < v) { result.version = v; result.path = m.captured(1); }
    }
    return result;
}
}
