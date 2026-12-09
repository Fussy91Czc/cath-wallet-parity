#include "walletrelease.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

// Uses the shipping parser, not a second implementation of its regular expressions.
// Build with -I wallet/android and Qt6Core; run with an HTML snapshot and optional
// Channel=version assertions. Channel=none asserts that the channel is withheld.
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    QTextStream error(stderr);
    if (args.size() < 2) {
        error << "usage: check-release-channels PAGE.html [Android=1.0.33 ... Debian13=none]\n";
        return 2;
    }
    QFile input(args.at(1));
    if (!input.open(QIODevice::ReadOnly)) {
        error << "Cannot read input HTML\n";
        return 2;
    }
    const auto bytes = input.read(256 * 1024 + 1);
    if (bytes.size() > 256 * 1024) {
        error << "Page exceeds the shipping updater's 256 KiB limit\n";
        return 2;
    }
    const auto html = QString::fromUtf8(bytes);
    using cath_release::Channel;
    const QList<QPair<QString, Channel>> channels{
        {"Android", Channel::Android}, {"Windows", Channel::Windows},
        {"AppImage", Channel::AppImage}, {"Ubuntu22", Channel::Ubuntu22},
        {"Debian13", Channel::Debian13}, {"Debian11", Channel::Debian11},
        {"Unsupported", Channel::Unsupported}
    };
    QJsonObject result;
    for (const auto &channel : channels) {
        const auto release = cath_release::latest(cath_release::pattern(channel.second), html);
        QJsonObject entry;
        entry.insert("version", release.version.isNull() ? QJsonValue() : QJsonValue(release.version.toString()));
        entry.insert("path", release.path);
        result.insert(channel.first, entry);
    }
    bool ok = true;
    for (int i = 2; i < args.size(); ++i) {
        const auto assertion = args.at(i);
        const auto split = assertion.indexOf('=');
        const auto name = assertion.left(split);
        const auto expected = assertion.mid(split + 1);
        if (split <= 0 || !result.contains(name) || expected.isEmpty()) {
            error << "Invalid assertion: " << assertion << '\n';
            return 2;
        }
        const auto entry = result.value(name).toObject();
        const bool matches = expected == "none"
            ? entry.value("version").isNull() && entry.value("path").toString().isEmpty()
            : entry.value("version").toString() == expected;
        if (!matches) {
            error << "Channel assertion failed: " << assertion << '\n';
            ok = false;
        }
    }
    QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << '\n';
    return ok ? 0 : 1;
}
