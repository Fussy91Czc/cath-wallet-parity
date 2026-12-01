#include "nativewallet.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>

// The native wallet address book is part of the encrypted wallet cache.
// Its network, lifetime and unlock state are the active book's, not global settings.
void NativeWallet::loadContacts()
{
    if (!isOpen() || busy() || m_contactsBusy) return;
    m_busy = m_contactsBusy = true;
    m_contactsStatus = m_contactsSavePending
        ? tr("Změna v adresáři čeká na uložení. Použij Zopakovat uložení adresáře.") : QString();
    emit changed(); emit contactsChanged();
    readContacts(m_contactsStatus);
}

void NativeWallet::readContacts(const QString &success)
{
    call("get_address_book", {{"entries", QJsonArray{}}}, [this, success](QJsonObject result) {
        QVariantList entries;
        // The native RPC omits an empty vector, including after deleting the last row.
        // A present but malformed value must still fail validation.
        bool valid = !result.contains("entries") || result.value("entries").isArray();
        QSet<qint64> indices;
        for (const auto &entry : result.value("entries").toArray()) {
            const auto row = entry.toObject();
            const auto index = row.value("index").toInteger(-1);
            const auto address = row.value("address").toString();
            if (index < 0 || index > 1000000 || indices.contains(index) || address.isEmpty() || address.size() > 200) {
                valid = false; break;
            }
            indices.insert(index);
            entries.append(QVariantMap{{"index", index}, {"name", row.value("description").toString()}, {"address", address}});
        }
        if (valid) {
            std::stable_sort(entries.begin(), entries.end(), [](const QVariant &a, const QVariant &b) {
                return QString::localeAwareCompare(a.toMap().value("name").toString(), b.toMap().value("name").toString()) < 0;
            });
            m_contacts = entries;
            m_contactsStatus = success;
        } else m_contactsStatus = tr("Adresář se nepodařilo ověřit. Zkus ho znovu načíst.");
        m_busy = m_contactsBusy = false;
        emit changed(); emit contactsChanged();
    }, [this] {
        m_contactsStatus = tr("Adresář se nepodařilo načíst. Uložené kontakty zůstávají v peněžence.");
        m_busy = m_contactsBusy = false;
        emit changed(); emit contactsChanged();
    });
}

void NativeWallet::storeContacts(const QString &success)
{
    m_contactsSavePending = true;
    m_contactsPendingSuccess = success;
    emit contactsChanged();
    call("store", {}, [this, success](QJsonObject) {
        m_contactsSavePending = false;
        m_contactsPendingSuccess.clear();
        emit contactSaved();
        readContacts(success);
    }, [this] {
        // A failed store is never reported as a durable save.
        readContacts(tr("Změna ještě není potvrzená na disku. Nezavírej peněženku a použij Zopakovat uložení adresáře."));
    });
}

void NativeWallet::retryContactsStore()
{
    if (!isOpen() || busy() || m_contactsBusy || !m_contactsSavePending) return;
    m_busy = m_contactsBusy = true;
    m_contactsStatus = tr("Ukládám změnu adresáře…");
    emit changed(); emit contactsChanged();
    // Retry only persistence. Repeating add/delete would create a duplicate
    // or delete the next entry after native indices have shifted.
    storeContacts(m_contactsPendingSuccess);
}

void NativeWallet::saveContact(const QString &inputName, const QString &inputAddress, int index)
{
    if (!isOpen() || busy() || m_contactsBusy) return;
    if (m_contactsSavePending) {
        m_contactsStatus = tr("Nejprve zopakuj uložení předchozí změny adresáře."); emit contactsChanged(); return;
    }
    const auto name = inputName.trimmed(), address = inputAddress.trimmed();
    static const QRegularExpression base58(QStringLiteral("\\A[1-9A-HJ-NP-Za-km-z]{95}(?:[1-9A-HJ-NP-Za-km-z]{11})?\\z"));
    if (name.isEmpty() || name.size() > 80 || name.contains(QChar(0)) || name.contains('\n') || name.contains('\r') || !base58.match(address).hasMatch()) {
        m_contactsStatus = tr("Zadej jméno do 80 znaků a celou adresu CATH."); emit contactsChanged(); return;
    }
    bool exists = index == -1;
    for (const auto &entry : m_contacts) {
        const auto row = entry.toMap();
        if (row.value("index").toInt() == index) exists = true;
        if (row.value("address").toString() == address && row.value("index").toInt() != index) {
            m_contactsStatus = tr("Tato adresa už je v adresáři. Uprav existující kontakt."); emit contactsChanged(); return;
        }
    }
    if (!exists) { m_contactsStatus = tr("Kontakt se změnil. Znovu načti adresář."); emit contactsChanged(); return; }
    m_busy = m_contactsBusy = true;
    m_contactsStatus = tr("Ověřuji adresu příjemce…"); emit changed(); emit contactsChanged();
    const auto failed = [this] {
        m_busy = m_contactsBusy = false;
        m_contactsStatus = tr("Kontakt se nepodařilo uložit. Zkontroluj adresu a zkus to znovu.");
        emit changed(); emit contactsChanged();
    };
    call("validate_address", {{"address",address},{"any_net_type",false},{"allow_openalias",false}},
         [this, name, address, index, failed](QJsonObject result) {
        if (!result.value("valid").toBool() || result.value("nettype").toString() != "mainnet") { failed(); return; }
        QJsonObject params{{"address",address},{"description",name}};
        const QString method = index == -1 ? QStringLiteral("add_address_book") : QStringLiteral("edit_address_book");
        if (index != -1) { params["index"] = index; params["set_address"] = true; params["set_description"] = true; }
        call(method, params, [this](QJsonObject) { storeContacts(tr("Kontakt je uložený.")); }, failed);
    }, failed);
}

void NativeWallet::deleteContact(int index, const QString &expectedAddress)
{
    if (!isOpen() || busy() || m_contactsBusy || index < 0) return;
    if (m_contactsSavePending) {
        m_contactsStatus = tr("Nejprve zopakuj uložení předchozí změny adresáře."); emit contactsChanged(); return;
    }
    bool found = false;
    for (const auto &entry : m_contacts) {
        const auto row = entry.toMap();
        if (row.value("index").toInt() == index && row.value("address").toString() == expectedAddress) found = true;
    }
    if (!found) { m_contactsStatus = tr("Kontakt se změnil. Znovu načti adresář."); emit contactsChanged(); return; }
    m_busy = m_contactsBusy = true; emit changed(); emit contactsChanged();
    call("delete_address_book", {{"index",index}}, [this](QJsonObject) { storeContacts(tr("Kontakt je odstraněný.")); }, [this] {
        m_busy = m_contactsBusy = false; m_contactsStatus = tr("Kontakt se nepodařilo odstranit.");
        emit changed(); emit contactsChanged();
    });
}
