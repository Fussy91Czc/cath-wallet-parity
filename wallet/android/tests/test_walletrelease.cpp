#include "../walletrelease.h"
#include <QCoreApplication>
#include <QDebug>
using namespace cath_release;
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    auto verify = [](bool condition, const char *description) { if (!condition) qCritical() << description; return condition; };
    bool ok = true;
    {
        const QList<QPair<Channel,QString>> channels{
            {Channel::Android,"CATH-Wallet-Android-arm64-%1.apk"},
            {Channel::Windows,"CATH-Wallet-%1-Windows-x64.zip"},
            {Channel::AppImage,"CATH-Wallet-%1-Linux-x86_64.AppImage"},
            {Channel::Ubuntu22,"CATH-Wallet-%1-Ubuntu22.04-amd64.deb"},
            {Channel::Debian13,"CATH-Wallet-%1-Debian13-amd64.deb"},
            {Channel::Debian11,"CATH-Wallet-%1-Linux-Legacy-Debian11-x86_64.tar.gz"}
        };
        QString html;
        for (const auto &item: channels) {
            for (const QString &version: {QString("1.0.5"), QString("1.0.10"), QString("1.0.9")})
                html += "<a href=\"/cath/downloads/" + item.second.arg(version) + "\">release</a>";
        }
        for (const auto &item: channels) {
            const auto p = pattern(item.first);
            ok &= verify(p.isValid(), "Invalid channel pattern");
            const auto release = latest(p,html);
            ok &= verify(release.version.toString()==QString("1.0.10"),"Wrong version ordering");
            ok &= verify(release.path==QString("/cath/downloads/")+item.second.arg("1.0.10"),"Wrong platform path");
            const QString fake = "<a href=\"https://evil.example/cath/downloads/"+item.second.arg("9.0.0")+
              "\"></a><a href=\"/cath/downloads/"+item.second.arg("99.0.0")+"-candidate\"></a>"+
              "<a data-href=\"/cath/downloads/"+item.second.arg("88.0.0")+"\"></a>";
            ok &= verify(latest(p,fake).version.isNull(),"Foreign/candidate/nonhref link accepted");
        }
        ok &= verify(latest(pattern(Channel::Unsupported),html).version.isNull(),"Unsupported channel selected");
    }
    if (ok) qInfo() << "All six release channels verified";
    return ok ? 0 : 1;
}
