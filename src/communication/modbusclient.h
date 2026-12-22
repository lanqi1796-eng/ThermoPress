#pragma once
#include "monitoring.h"
#include <QObject>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE
class QModbusReply;
class QModbusTcpClient;
class QTimer;
QT_END_NAMESPACE

Q_DECLARE_METATYPE(Monitor::Sample)

// 只在通信线程运行。一次连接同时最多有一个未完成的请求。
class ModbusClient final : public QObject
{
    Q_OBJECT
public:
    enum class State { Disconnected, Connecting, Connected, Reading, RetryWait };
    Q_ENUM(State)

public slots:
    void initialize();
    void connectToDevice(quint64 session, const QString &host, int port, int intervalMs);
    void disconnectDevice();
    void readOnce() { request(true); }

signals:
    void stateChanged(quint64 session, ModbusClient::State state, const QString &message);
    void registersReady(const Monitor::Sample &sample, bool manual);
    void readFailed(quint64 session, const QString &message);
    void totalsChanged(quint64 session, int sent, int succeeded, int failed, int skipped);

private:
    void setState(State state, const QString &message = {});
    void openDevice();
    void releaseDevice();
    void retry(const QString &reason);
    void request(bool manual);
    void finishRead(QModbusReply *reply);
    void failRead(const QString &message, bool timeout = false);
    void reportTotals();

    quint64 m_session = 0;
    QString m_host;
    int m_port = 0, m_interval = 0;
    State m_state = State::Disconnected;
    QModbusTcpClient *m_device = nullptr;
    QPointer<QModbusReply> m_pending;
    QTimer *m_poll = nullptr, *m_deadline = nullptr;
    Monitor::Recovery m_recovery;
    bool m_manual = false;
    int m_sent = 0, m_succeeded = 0, m_failed = 0, m_skipped = 0;
};
