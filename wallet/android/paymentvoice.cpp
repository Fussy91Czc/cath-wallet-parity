#include "nativewallet.h"
#include "voicelimits.h"
#include "paymentattachment.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QGuiApplication>
#include <QFileInfo>
#include <algorithm>
#include <sodium.h>

namespace {
constexpr qsizetype MaxResponse = 1024 * 1024;
bool writeVoiceJson(const QString &path, const QJsonObject &record);
QJsonObject readVoiceJson(const QString &path);

unsigned char *bytes(QByteArray &data) { return reinterpret_cast<unsigned char *>(data.data()); }
const unsigned char *bytes(const QByteArray &data) { return reinterpret_cast<const unsigned char *>(data.constData()); }

bool hex64(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return pattern.match(value).hasMatch();
}

QString hash(const QByteArray &ciphertext)
{
    return QString::fromLatin1(QCryptographicHash::hash(ciphertext, QCryptographicHash::Sha256).toHex());
}

QString keyMessage(const QString &address, const QString &key)
{
    return QStringLiteral("CATH-VOICE-REGISTER-1\n%1\n%2").arg(address, key);
}

QString proofMessage(const QString &address, const QString &id, const QString &digest, const QString &format)
{
    return QStringLiteral("CATH-VOICE-PROOF-1\n%1\n%2\n%3\n%4").arg(address, id, digest, format);
}

}

void NativeWallet::voiceRequest(const QJsonObject &payload, Result success, OnError error)
{
    QNetworkRequest request(QUrl(QStringLiteral("https://lajkto.eu/cath/mainnet/payment-voice.php")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply = voiceNetwork.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    reply->setReadBufferSize(MaxResponse + 1);
    connect(reply, &QIODevice::readyRead, this, [reply] {
        if (reply->bytesAvailable() > MaxResponse) reply->abort();
    });
    const auto generation = epoch;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, success = std::move(success), error = std::move(error)] {
        reply->deleteLater();
        if (generation != epoch || !isOpen()) return;
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200 ||
            reply->bytesAvailable() > MaxResponse) {
            error();
            return;
        }
        const auto result = QJsonDocument::fromJson(reply->readAll()).object();
        if (!result.value("ok").toBool()) { error(); return; }
        success(result);
    });
}

void NativeWallet::voiceSign(const QString &message, std::function<void(QString)> next, OnError error)
{
    call("sign", {{"data", message}, {"signature_type", "spend"}}, [next = std::move(next), error](QJsonObject result) {
        const QString signature = result.value("signature").toString();
        if (!signature.startsWith("SigV2") || signature.size() > 120) { error(); return; }
        next(signature);
    }, error);
}

void NativeWallet::voiceKey(std::function<void(QByteArray)> next, OnError error)
{
    call("query_key", {{"key_type", "view_key"}}, [next = std::move(next), error](QJsonObject result) {
        const auto key = result.take("key").toString();
        if (!hex64(key)) { error(); return; }
        QByteArray view = QByteArray::fromHex(key.toLatin1());
        const QByteArray domain("CATH-VOICE-X25519-V1");
        QByteArray seed(crypto_box_SEEDBYTES, Qt::Uninitialized);
        const int derived = crypto_generichash(bytes(seed), size_t(seed.size()), bytes(domain), domain.size(),
                                               bytes(view), size_t(view.size()));
        sodium_memzero(view.data(), view.size());
        if (derived != 0) { sodium_memzero(seed.data(), seed.size()); error(); return; }
        next(std::move(seed));
    }, error);
}

void NativeWallet::registerVoice()
{
    registerPaymentInbox(false);
}

void NativeWallet::registerPaymentInbox(bool automatic)
{
    if (!isOpen() || busy()) return;
    m_nextVoiceRegistration = QDateTime::currentSecsSinceEpoch() + 300;
    m_busy = true;
    emit changed();
    const auto failed = [this, automatic] {
        if (automatic) { m_busy = false; emit changed(); }
        else fail(tr("Příjem zpráv a zvuku se zatím nepodařilo zapnout. Peněženka to zkusí znovu automaticky."));
    };
    voiceKey([this, failed, automatic](QByteArray seed) {
        QByteArray publicKey(crypto_box_PUBLICKEYBYTES, Qt::Uninitialized);
        QByteArray secretKey(crypto_box_SECRETKEYBYTES, Qt::Uninitialized);
        crypto_box_seed_keypair(bytes(publicKey), bytes(secretKey), bytes(seed));
        sodium_memzero(seed.data(), seed.size());
        sodium_memzero(secretKey.data(), secretKey.size());
        const QString key = QString::fromLatin1(publicKey.toHex());
        const QString address = m_address;
        voiceSign(keyMessage(address,key), [this, address, key, failed, automatic](const QString &signature) {
            voiceRequest({{"action","register"}, {"address",address}, {"key",key}, {"signature",signature}},
                         [this, address, key, failed, automatic](QJsonObject) {
                             if (!writeVoiceJson(dir.filePath("payment-registration.json"),
                                 {{"owner", address}, {"key", key}, {"version", 1}})) { failed(); return; }
                             finish(automatic ? QString() : tr("Příjem zpráv a zvuku je zapnutý pro tuto adresu."));
                             m_nextVoiceIndex=0;refreshVoiceIndex(); }, failed);
        }, failed);
    }, failed);
}

void NativeWallet::attachVoice(const QString &target, const QString &displayAddress, const QString &standardAddress,
                              qint64 amount, const QString &symbol, const QJsonObject &voice)
{
    const auto failed = [this] { fail(tr("Příjemce zatím nemá ověřený příjem příloh nebo služba neodpovídá. Otevření nové peněženky příjem zapne automaticky. Platbu lze připravit znovu po obnovení služby nebo bez přílohy.")); };
    if (standardAddress == m_address) { fail(tr("Pro zprávu nebo zvuk k platbě zvol jinou peněženku než tuto.")); return; }
    const auto encoded = cath_attachment::encode(voice);
    if (!encoded.valid) { fail(tr("Zpráva nebo nahrávka není platná. Zpráva může mít nejvýše 4096 bajtů v UTF-8.")); return; }
    const auto selected = encoded.format;
    const auto raw = encoded.data;
    const bool hasMessage = !voice.value("text").toString().isEmpty();
    const bool hasAudio = voice.contains("data");
    voiceRequest({{"action","key"}, {"address",standardAddress}},
                 [this, target, displayAddress, standardAddress, amount, symbol, raw, selected, hasMessage, hasAudio, failed](QJsonObject result) {
        if (selected == cath_attachment::EnvelopeFormat &&
            !result.value("formats").toArray().contains(cath_attachment::EnvelopeFormat)) {
            fail(tr("Služba zatím nepodporuje zprávy k platbám. Platba nebyla připravena; zkus to po aktualizaci služby."));
            return;
        }
        const auto hexKey = result.value("key").toString();
        const auto signature = result.value("signature").toString();
        if (!hex64(hexKey) || !signature.startsWith("SigV2") || signature.size() > 120) { failed(); return; }
        call("verify", {{"data", keyMessage(standardAddress,hexKey)}, {"address",standardAddress}, {"signature",signature}},
             [this, target, displayAddress, standardAddress, amount, symbol, raw, selected, hexKey, hasMessage, hasAudio, failed](QJsonObject check) {
            if (!check.value("good").toBool() || check.value("signature_type").toString() != "spend" ||
                check.value("old").toBool()) { failed(); return; }
            const auto publicKey = QByteArray::fromHex(hexKey.toLatin1());
            QByteArray ciphertext(raw.size() + crypto_box_SEALBYTES, Qt::Uninitialized);
            if (crypto_box_seal(bytes(ciphertext), bytes(raw), raw.size(), bytes(publicKey)) != 0) { failed(); return; }
            const QJsonObject attachment{{"to",standardAddress}, {"format",selected}, {"key",hexKey},
                                         {"ciphertext",QString::fromLatin1(ciphertext.toBase64())}};
            // Keep a separate encrypted copy for the sender's history. The
            // recipient's sealed box cannot be decrypted by the sender.
            voiceKey([this,target,displayAddress,amount,symbol,raw,selected,attachment,hasMessage,hasAudio,failed](QByteArray seed) {
                QByteArray pk(crypto_box_PUBLICKEYBYTES,Qt::Uninitialized),sk(crypto_box_SECRETKEYBYTES,Qt::Uninitialized);
                const auto derived=crypto_box_seed_keypair(bytes(pk),bytes(sk),bytes(seed));
                sodium_memzero(seed.data(),seed.size());sodium_memzero(sk.data(),sk.size());
                QByteArray local(raw.size()+crypto_box_SEALBYTES,Qt::Uninitialized);
                if (derived!=0 || crypto_box_seal(bytes(local),bytes(raw),raw.size(),bytes(pk))!=0) {failed();return;}
                QJsonObject own{{"format",selected},{"ciphertext",QString::fromLatin1(local.toBase64())}};
                prepareTransfer(QJsonArray{QJsonObject{{"address",target},{"amount",amount}}},amount,
                    {{"recipient",displayAddress},{"variableSymbol",symbol},{"voice",attachment},{"voiceLocal",own},
                     {"hasMessage",hasMessage},{"hasAudio",hasAudio}});
            },failed);
        }, failed);
    }, failed);
}

namespace {
bool writeVoiceJson(const QString &path,const QJsonObject &record) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFile::ReadOwner|QFile::WriteOwner);
    const auto data=QJsonDocument(record).toJson(QJsonDocument::Compact);
    return file.write(data)==data.size() && file.commit();
}
QJsonObject readVoiceJson(const QString &path) {
    QFile f(path);
    if (!QFileInfo::exists(path) || QFileInfo(path).isSymLink() || !f.open(QIODevice::ReadOnly) || f.size()>MaxResponse) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
}
bool NativeWallet::saveAcceptedVoice() const
{
    if (!pending.value("voice").isObject()) return true;
    auto record = pending.value("voice").toObject();
    const auto id = pending.value("id").toString();
    if (!hex64(id) || !dir.mkpath("voice-outbox")) return false;
    if (pending.value("voiceLocal").isObject()) {
        auto own=pending.value("voiceLocal").toObject();
        own.insert("id",id);own.insert("owner",m_address);
        if (!dir.mkpath("voice-sent") || !writeVoiceJson(dir.filePath("voice-sent/"+id+".json"),own)) return false;
    }
    record.insert("id", id);
    QSaveFile file(dir.filePath("voice-outbox/" + id + ".json"));
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    const auto data = QJsonDocument(record).toJson(QJsonDocument::Compact);
    return file.write(data) == data.size() && file.commit();
}

void NativeWallet::retryVoice()
{
    if (!isOpen() || busy()) return;
    const QDir outbox(dir.filePath("voice-outbox"));
    const auto files = outbox.entryList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
    if (files.isEmpty()) { finish(tr("Žádné zprávy ani zvukové přílohy nečekají na doručení.")); return; }
    QFile file(outbox.filePath(files.first()));
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaxResponse) { fail(tr("Rozpracovanou přílohu nelze načíst.")); return; }
    const auto record = QJsonDocument::fromJson(file.readAll()).object();
    if (record.value("id").toString() + ".json" != files.first()) { fail(tr("Rozpracovanou přílohu nelze ověřit.")); return; }
    uploadAcceptedVoice(record);
}

void NativeWallet::maybeRetryAttachment()
{
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (!isOpen() || busy() || committed || !pending.isEmpty() || now < m_nextAttachmentRetry) return;
    const QDir outbox(dir.filePath("voice-outbox"));
    if (outbox.entryList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks).isEmpty()) return;
    // Set a floor before reading the journal as damaged files must not spin.
    m_nextAttachmentRetry = now + 60;
    retryVoice();
}

void NativeWallet::uploadAcceptedVoice(const QJsonObject &record)
{
    const QString id = record.value("id").toString();
    const QString to = record.value("to").toString();
    const QString format = record.value("format").toString();
    const QString key = record.value("key").toString();
    const auto ciphertext = QByteArray::fromBase64(record.value("ciphertext").toString().toLatin1());
    const auto failed = [this] {
        m_attachmentRetryFailures = std::min(m_attachmentRetryFailures + 1, 5);
        const auto delay = std::min(300, 15 * (1 << m_attachmentRetryFailures));
        m_nextAttachmentRetry = QDateTime::currentSecsSinceEpoch() + delay;
        fail(tr("Platba byla odeslána. Příloha je bezpečně uložená a její doručení se zopakuje automaticky."));
    };
    if (!isOpen() || busy()) return;
    if (!hex64(id) || !hex64(key) || to.size() != 95 ||
        !cath_attachment::validCiphertextSize(ciphertext.size(), format)) {
        failed();
        return;
    }
    m_busy = true;
    m_status = tr("Doručuji šifrovanou přílohu k platbě…");
    emit changed();
    const auto digest = hash(ciphertext);
    const auto message = proofMessage(to, id, digest, format);
    call("get_tx_proof", {{"txid",id}, {"address",to}, {"message",message}},
         [this, record, to, id, digest, key, format, failed](QJsonObject proofResponse) {
        const auto proof = proofResponse.value("signature").toString();
        if (!proof.startsWith("OutProofV2") || proof.size() > 2400) { failed(); return; }
        const QString from = m_address;
        const auto canonical = QStringList({"CATH-VOICE-UPLOAD-1",from,to,id,digest,key,format,proof}).join('\n');
        voiceSign(canonical, [this, from, id, record, proof, failed](const QString &signature) {
            QJsonObject payload = record;
            payload.insert("action","upload");
            payload.insert("from",from);
            payload.insert("proof",proof);
            payload.insert("signature",signature);
            voiceRequest(payload, [this, id, failed](QJsonObject) {
                if (!QFile::remove(dir.filePath("voice-outbox/" + id + ".json"))) { failed(); return; }
                m_attachmentRetryFailures=0;
                m_nextAttachmentRetry=QDateTime::currentSecsSinceEpoch()+15;
                finish(tr("Platba byla odeslána a její příloha doručena do schránky příjemce."));
                refresh();
            }, failed);
        }, failed);
    }, failed);
}

void NativeWallet::setAutoVoice(bool value) {
    if (m_autoVoice==value) return;
    m_autoVoice=value;
    QSettings().setValue(QStringLiteral("voice/automatic"),value);
    emit changed();
}
qint64 NativeWallet::voiceBaseline() {
    const auto path=dir.filePath("voice-baseline.json");
    const auto record=readVoiceJson(path);
    const auto height=record.value("height").toInteger(-1);
    if (record.value("owner").toString()==m_address && height>0) return height;
    if (QFileInfo::exists(path) || m_networkBlocks<1) return -1;
    if (!writeVoiceJson(path,{{"owner",m_address},{"height",m_networkBlocks}})) return -1;
    return m_networkBlocks;
}
void NativeWallet::updateVoiceIds(const QSet<QString> &remote) {
    QSet<QString> ids;
    for (const auto &value:std::as_const(m_history)) {
        const auto row=value.toMap();
        const auto id=row.value("id").toString();
        if (!hex64(id)) continue;
        const bool incoming=row.value("incoming").toBool();
        if ((incoming && remote.contains(id)) ||
            QFileInfo::exists(dir.filePath((incoming?"voice-inbox/":"voice-sent/")+id+".json")))
            ids.insert(id);
    }
    if (ids!=m_voiceIds) {m_voiceIds=ids;emit changed();}
}
void NativeWallet::refreshVoiceIndex() {
    if (m_testPublicRead || !isOpen() || !syncReady() || busy() || committed || m_voiceIndexPending ||
        !QRegularExpression(QStringLiteral("^C[1-9A-HJ-NP-Za-km-z]{94}$")).match(m_address).hasMatch()) return;
    updateVoiceIds(m_remoteVoiceIds);
    const qint64 now=QDateTime::currentSecsSinceEpoch();
    const auto registration=readVoiceJson(dir.filePath("payment-registration.json"));
    if (registration.value("owner").toString()!=m_address && now>=m_nextVoiceRegistration) {
        registerPaymentInbox(true);return;
    }
    // Initialize a durable baseline so installing this feature does not play
    // every historical payment at once.
    voiceBaseline();
    if (now<m_nextVoiceIndex) {maybeRetryAttachment();maybeAutoVoice();return;}
    m_nextVoiceIndex=now+60;
    m_voiceIndexPending=true;
    const auto failed=[this]{m_voiceIndexPending=false;maybeRetryAttachment();maybeAutoVoice();};
    const auto address=m_address;
    QByteArray nonce(16,Qt::Uninitialized);
    randombytes_buf(nonce.data(),size_t(nonce.size()));
    const auto stamp=QString::number(now),ticket=QString::fromLatin1(nonce.toHex());
    const auto canonical=QStringList({"CATH-VOICE-INDEX-1",address,stamp,ticket}).join('\n');
    voiceSign(canonical,[this,address,stamp,ticket,failed](const QString &signature) {
        voiceRequest({{"action","index"},{"address",address},{"timestamp",stamp},{"nonce",ticket},{"signature",signature}},
            [this](QJsonObject result) {
                m_voiceIndexPending=false;
                const auto rows=result.value("ids").toArray();
                if (rows.size()>2000) return;
                QSet<QString> ids;
                for (const auto &v:rows) {
                    const auto id=v.toString();
                    if (!hex64(id)) return;
                    ids.insert(id);
                }
                m_remoteVoiceIds=ids;
                updateVoiceIds(ids);
                maybeRetryAttachment();
                maybeAutoVoice();
            },failed);
    },failed);
}
void NativeWallet::maybeAutoVoice() {
    if (!m_autoVoice || m_voiceAudioBusy || busy() || !syncReady() || !pending.isEmpty() ||
        QGuiApplication::applicationState()!=Qt::ApplicationActive) return;
    const auto baseline=voiceBaseline();
    if (baseline<1) return;
    // Oldest eligible confirmed payment first, one per refresh cycle.
    for (auto it=m_history.crbegin();it!=m_history.crend();++it) {
        const auto row=it->toMap();
        const auto id=row.value("id").toString();
        if (!row.value("incoming").toBool() || row.value("height").toLongLong()<baseline ||
            !m_voiceIds.contains(id) || m_voiceAttempted.contains(id) ||
            QFileInfo::exists(dir.filePath("voice-played/"+id+".json"))) continue;
        m_voiceAttempted.insert(id);
        playPaymentVoice(id,true);return;
    }
}
void NativeWallet::receiveVoice(const QString &id) {playPaymentVoice(id,false);}
void NativeWallet::playPaymentVoice(const QString &id,bool automatic) {
    if (!isOpen() || busy() || m_voiceAudioBusy || !hex64(id)) return;
    bool found=false,incoming=false;
    for (const auto &value:std::as_const(m_history)) {
        const auto row=value.toMap();
        if (row.value("id").toString()!=id) continue;
        incoming=row.value("incoming").toBool();
        if (automatic && (!incoming || row.value("height").toLongLong()<0)) return;
        found=true;break;
    }
    if (!found) return;
    m_busy=true;emit changed();
    const auto failed=[this,automatic] {
        if (automatic) {m_busy=false;emit changed();}
        else fail(tr("K platbě není dostupná ověřená příloha. Doručení může ještě probíhat."));
    };
    const auto cached=readVoiceJson(dir.filePath((incoming?"voice-inbox/":"voice-sent/")+id+".json"));
    if (!cached.isEmpty() && cached.value("id").toString()==id && cached.value("owner").toString()==m_address) {
        openVoiceRecord(id,cached,incoming,automatic,failed);return;
    }
    if (!incoming) {failed();return;}
    const auto address=m_address;
    QByteArray nonce(16,Qt::Uninitialized);randombytes_buf(nonce.data(),size_t(nonce.size()));
    const auto stamp=QString::number(QDateTime::currentSecsSinceEpoch()),ticket=QString::fromLatin1(nonce.toHex());
    const auto canonical=QStringList({"CATH-VOICE-INBOX-1",address,id,stamp,ticket}).join('\n');
    voiceSign(canonical,[this,address,id,stamp,ticket,automatic,failed](const QString &signature) {
        voiceRequest({{"action","inbox"},{"address",address},{"id",id},{"timestamp",stamp},{"nonce",ticket},{"signature",signature}},
            [this,id,automatic,failed](QJsonObject result) {openVoiceRecord(id,result,true,automatic,failed);},failed);
    },failed);
}
void NativeWallet::openVoiceRecord(const QString &id,const QJsonObject &record,bool incoming,bool automatic,OnError failed) {
    const auto format=record.value("format").toString();
    const auto ciphertext=QByteArray::fromBase64(record.value("ciphertext").toString().toLatin1());
    if (!cath_attachment::validCiphertextSize(ciphertext.size(),format)) {failed();return;}
    if (!incoming) {decryptVoiceRecord(id,record,false,automatic,failed);return;}
    const auto proof=record.value("proof").toString();
    if (!proof.startsWith("OutProofV2") || proof.size()>2400) {failed();return;}
    const auto message=proofMessage(m_address,id,hash(ciphertext),format);
    call("check_tx_proof",{{"txid",id},{"address",m_address},{"message",message},{"signature",proof}},
        [this,id,record,automatic,failed](QJsonObject check) {
            if (!check.value("good").toBool() || check.value("received").toInteger(0)<=0) {failed();return;}
            decryptVoiceRecord(id,record,true,automatic,failed);
        },failed);
}
void NativeWallet::decryptVoiceRecord(const QString &id,const QJsonObject &record,bool incoming,bool automatic,OnError failed) {
    const auto format=record.value("format").toString();
    const auto ciphertext=QByteArray::fromBase64(record.value("ciphertext").toString().toLatin1());
    voiceKey([this,id,record,format,ciphertext,incoming,automatic,failed](QByteArray seed) {
        QByteArray pk(crypto_box_PUBLICKEYBYTES,Qt::Uninitialized),sk(crypto_box_SECRETKEYBYTES,Qt::Uninitialized);
        const auto derived=crypto_box_seed_keypair(bytes(pk),bytes(sk),bytes(seed));
        sodium_memzero(seed.data(),seed.size());
        QByteArray raw(ciphertext.size()-crypto_box_SEALBYTES,Qt::Uninitialized);
        const int opened=derived==0?crypto_box_seal_open(bytes(raw),bytes(ciphertext),ciphertext.size(),bytes(pk),bytes(sk)):-1;
        sodium_memzero(sk.data(),sk.size());
        if (opened!=0) {sodium_memzero(raw.data(),raw.size());failed();return;}
        const auto attachment=cath_attachment::decode(raw,format);
        if (!attachment.valid) {sodium_memzero(raw.data(),raw.size());failed();return;}
        if (incoming) {
            const QJsonObject saved{{"id",id},{"owner",m_address},{"format",format},{"proof",record.value("proof")},
                                    {"ciphertext",record.value("ciphertext")}};
            if (!dir.mkpath("voice-inbox") || !writeVoiceJson(dir.filePath("voice-inbox/"+id+".json"),saved)) {
                sodium_memzero(raw.data(),raw.size());failed();return;
            }
        }
        // Persist a per-wallet marker, so a replay remains manual after a restart.
        if (incoming && (!dir.mkpath("voice-played") ||
             !writeVoiceJson(dir.filePath("voice-played/"+id+".json"),{{"id",id}}))) {
            if (automatic) {sodium_memzero(raw.data(),raw.size());failed();return;}
        }
        m_voiceIds.insert(id);
        finish(attachment.text.isEmpty() ? tr("Přehrávám ověřený zvuk k platbě.") : tr("Zpráva k platbě byla ověřena a dešifrována."));
        if (!attachment.text.isEmpty()) emit paymentMessageReceived(id,attachment.text);
        if (!attachment.audio.isEmpty()) emit voiceReceived(attachment.audio,attachment.audioFormat);
        sodium_memzero(raw.data(),raw.size());
    },failed);
}
