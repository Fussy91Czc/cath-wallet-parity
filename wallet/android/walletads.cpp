#include "walletads.h"
#include "vendor/amount_format.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <limits>

namespace {
constexpr qsizetype MaxCatalogBytes = 24 * 1024;
constexpr qint64 Day = 24 * 60 * 60;

quint64 rewardAtoms(const QString &input, QString *normalized = nullptr)
{
    if (input.size() > 30) return 0;
    bool valid = false;
    const auto canonical = LkctAmount::normalizeInput(input, &valid);
    if (!valid) return 0;
    const auto parts = canonical.split('.');
    const auto whole = parts.first().toULongLong(&valid);
    const auto fraction = parts.size() > 1 ? parts.last().leftJustified(8, '0').toUInt() : 0;
    if (!valid || whole > (std::numeric_limits<quint64>::max() - fraction) / 100000000) return 0;
    if (normalized) *normalized = canonical;
    return whole * 100000000 + fraction;
}

QVariantMap recentViews(const QVariantMap &views, qint64 now)
{
    QVariantMap recent;
    for (auto it = views.cbegin(); it != views.cend(); ++it) {
        const auto timestamp = it.value().toLongLong();
        if (timestamp >= now - Day && timestamp <= now) recent.insert(it.key(), timestamp);
    }
    return recent;
}
}

WalletAds::WalletAds(QObject *parent) : QObject(parent)
{
    m_enabled = settings.value("cathAds/enabled", false).toBool();
    m_whileLocked = settings.value("cathAds/whileLocked", false).toBool();
    m_minimum = settings.value("cathAds/minimum", "0.1").toString();
    if (!rewardAtoms(m_minimum)) m_minimum = "0.1";
    m_dailyLimit = qBound(1, settings.value("cathAds/dailyLimit", 3).toInt(), 24);
    m_country = settings.value("cathAds/country").toString();
    m_region = settings.value("cathAds/region").toString();
}

bool WalletAds::allowed() const
{
    return m_enabled && (m_walletOpen || m_whileLocked);
}

QVariantMap WalletAds::current() const
{
    return allowed() ? m_current : QVariantMap{};
}

void WalletAds::setEnabled(bool value)
{
    if (value == m_enabled) return;
    m_enabled = value;
    settings.setValue("cathAds/enabled", value);
    closeAd();
    if (allowed()) refresh();
}

void WalletAds::setWhileLocked(bool value)
{
    if (value == m_whileLocked) return;
    m_whileLocked = value;
    settings.setValue("cathAds/whileLocked", value);
    closeAd();
    if (allowed()) refresh();
}

void WalletAds::setWalletOpen(bool value)
{
    if (value == m_walletOpen) return;
    const bool wasAllowed = allowed();
    m_walletOpen = value;
    if (wasAllowed != allowed()) {
        closeAd();
        if (allowed()) refresh();
    }
}

bool WalletAds::save(const QString &minimum, int limit, const QString &country, const QString &region)
{
    static const QRegularExpression countryCode(QStringLiteral("\\A(?:[A-Z]{2})?\\z"));
    const auto code = country.trimmed().toUpper();
    QString normalized;
    if (!rewardAtoms(minimum, &normalized) || limit < 1 || limit > 24 || region.trimmed().size() > 48 ||
        !countryCode.match(code).hasMatch() || (code.isEmpty() && !region.trimmed().isEmpty())) {
        m_status = tr("Ověř odměnu, denní limit a dvoupísmenný kód země.");
        emit changed();
        return false;
    }
    m_minimum = normalized;
    m_dailyLimit = limit;
    m_country = code;
    m_region = region.trimmed();
    settings.setValue("cathAds/minimum", m_minimum);
    settings.setValue("cathAds/dailyLimit", m_dailyLimit);
    settings.setValue("cathAds/country", m_country);
    settings.setValue("cathAds/region", m_region);
    closeAd();
    m_status = tr("Nabídka pro příjem reklam byla uložena.");
    emit changed();
    if (allowed()) refresh();
    return true;
}

void WalletAds::refresh()
{
    if (!allowed() || m_loading || !m_current.isEmpty()) return;
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (recentViews(settings.value("cathAds/views").toMap(), now).size() >= m_dailyLimit) {
        m_status = tr("Denní limit reklam je vyčerpán.");
        emit changed();
        return;
    }
    m_loading = true;
    m_status.clear();
    emit changed();
    const auto id = ++requestId;
    QNetworkRequest request(QUrl(QStringLiteral("https://lajkto.eu/cath/mainnet/ads-campaigns.json")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(10000);
    auto *reply = network.get(request);
    reply->setReadBufferSize(MaxCatalogBytes + 1);
    connect(reply, &QIODevice::readyRead, this, [reply] {
        if (reply->bytesAvailable() > MaxCatalogBytes) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        if (id != requestId || !allowed()) return;
        m_loading = false;
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > MaxCatalogBytes ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            m_status = tr("Katalog reklam CATH teď není dostupný.");
        } else {
            show(QJsonDocument::fromJson(reply->readAll()).object());
        }
        emit changed();
    });
}

void WalletAds::show(const QJsonObject &catalog)
{
    if (catalog.value("version").toInt() != 1 || !catalog.value("campaigns").isArray()) {
        m_status = tr("Katalog reklam CATH nelze načíst.");
        return;
    }
    const auto now = QDateTime::currentSecsSinceEpoch();
    auto views = recentViews(settings.value("cathAds/views").toMap(), now);
    const auto minimum = rewardAtoms(m_minimum);
    static const QRegularExpression identifier(QStringLiteral("\\A[a-z0-9][a-z0-9-]{0,47}\\z"));
    for (const auto &entry : catalog.value("campaigns").toArray()) {
        const auto campaign = entry.toObject();
        const auto id = campaign.value("id").toString();
        const auto title = campaign.value("title").toString().trimmed();
        const auto copy = campaign.value("text").toString().trimmed();
        const auto reward = campaign.value("reward").toString();
        const auto country = campaign.value("country").toString();
        const auto region = campaign.value("region").toString();
        const auto link = QUrl(campaign.value("url").toString(), QUrl::StrictMode);
        if (views.size() >= m_dailyLimit || !identifier.match(id).hasMatch() || views.contains(id) ||
            title.isEmpty() || title.size() > 90 || copy.isEmpty() || copy.size() > 360 ||
            !link.isValid() || link.scheme() != "https" || link.host().isEmpty() || !link.userInfo().isEmpty() ||
            campaign.value("approved").toBool() != true || campaign.value("expires").toInteger() <= now ||
            rewardAtoms(reward) < minimum || (!country.isEmpty() && country != m_country) ||
            (!region.isEmpty() && region.compare(m_region, Qt::CaseInsensitive) != 0)) continue;
        m_current = {{"title", title}, {"text", copy}, {"url", link.toString()}, {"reward", reward}};
        views.insert(id, now);
        settings.setValue("cathAds/views", views);
        return;
    }
    m_status = tr("Pro tvoje nastavení teď není schválená kampaň.");
}

void WalletAds::openAd()
{
    if (!allowed() || m_current.isEmpty()) return;
    QDesktopServices::openUrl(QUrl(m_current.value("url").toString()));
}

void WalletAds::dismissAd()
{
    closeAd();
}

void WalletAds::closeAd()
{
    ++requestId;
    m_loading = false;
    m_current.clear();
    m_status.clear();
    emit changed();
}
