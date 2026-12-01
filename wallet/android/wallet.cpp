#include "wallet.h"
#include "voicelimits.h"
#include "vendor/amount_format.h"

#include <QAudioDevice>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <limits>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QPermissions>

namespace {
constexpr quint64 AtomsPerCath = 100000000;
constexpr int VoiceLimitMs = cath_voice::MaxMilliseconds;
constexpr qint64 VoiceLimitBytes = cath_voice::MaxRecordingBytes;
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
    m_playLimit.setSingleShot(true);
    m_playLimit.setInterval(VoiceLimitMs);
    connect(&m_playLimit,&QTimer::timeout,&m_player,&QMediaPlayer::stop);
    connect(&m_player,&QMediaPlayer::playbackStateChanged,this,[this](auto state) {
        if (state==QMediaPlayer::PlayingState) m_playLimit.start();
        else m_playLimit.stop();
    });
    connect(&m_player,&QMediaPlayer::durationChanged,this,[this](qint64 duration) {
        if (duration>VoiceLimitMs) {
            m_player.stop();
            failAudio(tr("Zvuk může trvat nejvýše 30 sekund."));
        }
    });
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
    m_recorder.setAudioBitRate(48000);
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
              && m_recorder.duration()>0 && m_recorder.duration()<=VoiceLimitMs
              && file.isFile() && file.size() > 128 && file.size() <= VoiceLimitBytes;
    if (!m_ready) {
        QFile::remove(m_file);
        failAudio(tr("Nahrávka je prázdná nebo překročila velikostní limit."));
        return;
    }
    emit audioChanged();
}

void Wallet::importMp3(const QUrl &source)
{
    if (m_recording || m_permissionPending || !m_session.isValid()) return;
    if (!source.isLocalFile() && source.scheme()!=QStringLiteral("content")) {
        failAudio(tr("Vyber místní MP3 soubor.")); return;
    }
    QFile file(source.isLocalFile()?source.toLocalFile():source.toString(QUrl::FullyEncoded));
    if (!file.open(QIODevice::ReadOnly)) {failAudio(tr("MP3 soubor nelze otevřít."));return;}
    const QByteArray data=file.read(cath_voice::MaxMp3Bytes+1);
    qint64 duration=0;
    if (!file.atEnd() || !cath_voice::mp3Duration(data,&duration)) {
        failAudio(tr("MP3 musí být platná nahrávka do 30 sekund a 512 kB."));return;
    }
    clearVoice();
    m_file=m_session.filePath(QStringLiteral("voice.mp3"));
    QSaveFile out(m_file);
    if (!out.open(QIODevice::WriteOnly) || out.write(data)!=data.size() || !out.commit()) {
        failAudio(tr("MP3 soubor se nepodařilo přiložit."));return;
    }
    m_ready=true;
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
    clearReceivedVoice();
    m_error.clear();
    m_player.setSource(QUrl::fromLocalFile(m_file));
    m_player.play();
    emit audioChanged();
}

void Wallet::clearVoice()
{
    clearReceivedVoice();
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

QByteArray Wallet::voiceData() const
{
    QFile file(m_file);
    const auto format=voiceFormat();
    const auto maximum=cath_voice::maxBytes(format);
    if (!m_ready || !file.open(QIODevice::ReadOnly) || file.size() > maximum)
        return {};
    const auto data=file.read(maximum+1);
    return file.atEnd() && cath_voice::validMedia(data,format) ? data : QByteArray{};
}

QString Wallet::voiceFormat() const
{
    return m_ready ? QFileInfo(m_file).suffix() : QString();
}

void Wallet::clearReceivedVoice()
{
    if (m_receivedFile.isEmpty()) return;
    m_player.stop();
    m_player.setSource({});
    QFile::remove(m_receivedFile);
    m_receivedFile.clear();
}

void Wallet::playReceivedVoice(const QByteArray &data, const QString &format)
{
    clearReceivedVoice();
    if (!m_session.isValid() || m_recording || !cath_voice::validMedia(data,format)) return;
    QFile file(m_session.filePath("received." + format));
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        file.remove();
        failAudio(tr("Nahrávku se nepodařilo uložit k přehrání."));
        return;
    }
    file.close();
    m_receivedFile = file.fileName();
    m_player.setSource(QUrl::fromLocalFile(m_receivedFile));
    m_player.play();
}
 
void Wallet::failAudio(const QString &message)
{
    m_error = message;
    emit audioChanged();
}
