#include "wallet.h"
#include "vendor/amount_format.h"

#include <QAudioDevice>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <limits>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QPermissions>

namespace {
constexpr quint64 AtomsPerCath = 100000000;
constexpr int VoiceLimitMs = 30000;
constexpr qint64 VoiceLimitBytes = 4 * 1024 * 1024;
}

Wallet::Wallet(QObject *parent)
    : QObject(parent), m_session(QDir::tempPath() + QStringLiteral("/cath-wallet-XXXXXX"))
{
    m_capture.setAudioInput(&m_input);
    m_capture.setRecorder(&m_recorder);
    m_player.setAudioOutput(&m_output);
    m_limit.setSingleShot(true);
    m_limit.setInterval(VoiceLimitMs);

    connect(&m_limit, &QTimer::timeout, this, &Wallet::stopVoice);
    connect(&m_recorder, &QMediaRecorder::durationChanged, this, [this](qint64 ms) {
        if (ms >= VoiceLimitMs && m_recording)
            stopVoice();
    });
    connect(&m_recorder, &QMediaRecorder::recorderStateChanged, this, [this](auto state) {
        if (state == QMediaRecorder::StoppedState && m_recording)
            finishRecording();
    });
    connect(&m_recorder, &QMediaRecorder::errorOccurred, this, [this](auto, const QString &) {
        m_recording = false;
        m_limit.stop();
        if (!m_file.isEmpty())
            QFile::remove(m_file);
        failAudio(tr("Nahrávku se nepodařilo uložit."));
    });
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, &Wallet::audioChanged);
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](auto, const QString &) {
        failAudio(tr("Nahrávku se nepodařilo přehrát."));
    });
}

QVariantMap Wallet::snapshot() const
{
    QFile file(QStringLiteral(":/qt/qml/CathWallet/assets/devnet-summary.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

QString Wallet::prepare(const QString &recipient, const QString &amount, const QString &note)
{
    const auto address = recipient.trimmed();
    static const QRegularExpression recipientPattern(QStringLiteral("\\A[A-Za-z0-9]{8,160}\\z"));
    if (!recipientPattern.match(address).hasMatch())
        return tr("Zadej adresu příjemce pro koncept.");
    if (note.size() > 280)
        return tr("Poznámka může mít nejvýše 280 znaků.");

    bool valid = false;
    const QString canonical = LkctAmount::normalizeInput(amount, &valid);
    if (!valid || amount.size() > 48)
        return tr("Zadej částku s nejvýše osmi desetinnými místy.");
    const auto parts = canonical.split(QLatin1Char('.'));
    const quint64 whole = parts.first().toULongLong(&valid);
    const quint64 fraction = parts.size() == 2
        ? parts.last().leftJustified(8, QLatin1Char('0')).toULongLong() : 0;
    if (!valid || whole > (std::numeric_limits<quint64>::max() - fraction) / AtomsPerCath)
        return tr("Částka překračuje rozsah peněženky.");
    if (whole == 0 && fraction == 0)
        return tr("Zadej kladnou částku.");

    m_draft = {
        {"recipient", address},
        {"amount", LkctAmount::formatCanonical(canonical, true)},
        {"note", note}
    };
    emit draftChanged();
    return {};
}

void Wallet::clearDraft()
{
    m_draft.clear();
    emit draftChanged();
    clearVoice();
}

void Wallet::startVoice()
{
    if (m_recording || m_permissionPending)
        return;
    if (!m_session.isValid()) {
        failAudio(tr("Nepodařilo se vytvořit dočasný adresář pro zvuk."));
        return;
    }

    auto *app = QCoreApplication::instance();
    const QMicrophonePermission permission;
    switch (app->checkPermission(permission)) {
    case Qt::PermissionStatus::Undetermined:
        m_permissionPending = true;
        app->requestPermission(permission, this, [this](const QPermission &reply) {
            if (!m_permissionPending)
                return;
            m_permissionPending = false;
            if (reply.status() == Qt::PermissionStatus::Granted)
                beginRecording();
            else
                failAudio(tr("Povol přístup k mikrofonu v nastavení systému."));
        });
        break;
    case Qt::PermissionStatus::Denied:
        failAudio(tr("Povol přístup k mikrofonu v nastavení systému."));
        break;
    case Qt::PermissionStatus::Granted:
        beginRecording();
        break;
    }
}

void Wallet::beginRecording()
{
    const auto device = QMediaDevices::defaultAudioInput();
    if (device.isNull()) {
        failAudio(tr("Systém nenašel dostupný mikrofon."));
        return;
    }

    QMediaFormat format(QMediaFormat::Ogg);
    format.setAudioCodec(QMediaFormat::AudioCodec::Opus);
    QString fileName = QStringLiteral("voice.ogg");
    if (!format.isSupported(QMediaFormat::Encode)) {
        format.setFileFormat(QMediaFormat::Mpeg4Audio);
        format.setAudioCodec(QMediaFormat::AudioCodec::AAC);
        fileName = QStringLiteral("voice.m4a");
    }
    if (!format.isSupported(QMediaFormat::Encode)) {
        failAudio(tr("Systém nemá dostupný kodek Opus ani AAC."));
        return;
    }

    clearVoice();
    m_file = m_session.filePath(fileName);
    m_input.setDevice(device);
    m_recorder.setMediaFormat(format);
    m_recorder.setAudioChannelCount(1);
    m_recorder.setAudioBitRate(64000);
    m_recorder.setOutputLocation(QUrl::fromLocalFile(m_file));
    m_recording = true;
    m_limit.start();
    m_recorder.record();
    emit audioChanged();
}

void Wallet::stopVoice()
{
    m_permissionPending = false;
    if (m_recording)
        m_recorder.stop();
}

void Wallet::finishRecording()
{
    m_limit.stop();
    m_recording = false;
    const QFileInfo file(m_file);
    m_ready = m_recorder.error() == QMediaRecorder::NoError
              && file.isFile() && file.size() > 128 && file.size() <= VoiceLimitBytes;
    if (!m_ready) {
        QFile::remove(m_file);
        failAudio(tr("Nahrávka je prázdná nebo překročila velikostní limit."));
        return;
    }
    emit audioChanged();
}

void Wallet::playVoice()
{
    if (!m_ready || m_recording)
        return;
    if (playing()) {
        m_player.stop();
        return;
    }
    m_error.clear();
    m_player.setSource(QUrl::fromLocalFile(m_file));
    m_player.play();
    emit audioChanged();
}

void Wallet::clearVoice()
{
    m_permissionPending = false;
    m_limit.stop();
    if (m_recording) {
        m_recording = false;
        m_recorder.stop();
    }
    m_player.stop();
    m_player.setSource({});
    if (!m_file.isEmpty())
        QFile::remove(m_file);
    m_ready = false;
    m_error.clear();
    emit audioChanged();
}

void Wallet::failAudio(const QString &message)
{
    m_error = message;
    emit audioChanged();
}
