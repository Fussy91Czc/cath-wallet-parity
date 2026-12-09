#pragma once
#include <QObject>
#include <QUrl>

class CathNodeHost;
class CathChainSnapshotAndroid final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool staged READ staged NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit CathChainSnapshotAndroid(CathNodeHost &node, QObject *parent=nullptr);
    bool busy() const { return m_busy; }
    bool staged() const;
    QString status() const { return m_status; }
    Q_INVOKABLE void exportDocument(const QUrl &uri);
    Q_INVOKABLE void stageDocument(const QUrl &uri);
    Q_INVOKABLE void discardStaged();
signals:
    void changed();
private:
    void transfer(const QUrl &uri, bool output);
    QString m_quarantine, m_scratch, m_status;
    CathNodeHost &m_node;
    bool m_busy=false;
};
