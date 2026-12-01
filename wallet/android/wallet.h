#pragma once

#include <QAudioInput>
#include <QAudioOutput>
#include <QMediaCaptureSession>
#include <QMediaPlayer>
#include <QMediaRecorder>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantMap>

class Wallet final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap snapshot READ snapshot CONSTANT)
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY draftChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY audioChanged)
    Q_PROPERTY(bool audioReady READ audioReady NOTIFY audioChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY audioChanged)
    Q_PROPERTY(QString audioError READ audioError NOTIFY audioChanged)

public:
    explicit Wallet(QObject *parent = nullptr);
    QVariantMap snapshot() const;
    QVariantMap draft() const { return m_draft; }
    bool recording() const { return m_recording; }
    bool audioReady() const { return m_ready; }
    bool playing() const { return m_player.playbackState() == QMediaPlayer::PlayingState; }
    QString audioError() const { return m_error; }

    Q_INVOKABLE QString prepare(const QString &recipient, const QString &amount, const QString &note);
    Q_INVOKABLE void clearDraft();
    Q_INVOKABLE void startVoice();
    Q_INVOKABLE void stopVoice();
    Q_INVOKABLE void playVoice();
    Q_INVOKABLE void importMp3(const QUrl &source);
    Q_INVOKABLE void clearVoice();
    Q_INVOKABLE QByteArray voiceData() const;
    Q_INVOKABLE QString voiceFormat() const;
    void playReceivedVoice(const QByteArray &data, const QString &format);
    void clearReceivedVoice();

signals:
    void draftChanged();
    void audioChanged();

private:
    void beginRecording();
    void finishRecording();
    void failAudio(const QString &message);

    QTemporaryDir m_session;
    QAudioInput m_input;
    QAudioOutput m_output;
    QMediaCaptureSession m_capture;
    QMediaRecorder m_recorder;
    QMediaPlayer m_player;
    QTimer m_limit;
    QTimer m_playLimit;
    QVariantMap m_draft;
    QString m_file;
    QString m_receivedFile;
    QString m_error;
    bool m_recording = false;
    bool m_ready = false;
    bool m_permissionPending = false;
};
