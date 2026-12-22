#include "modbusclient.h"
#include <QDateTime>
#include <QModbusDataUnit>
#include <QModbusReply>
#include <QModbusTcpClient>
#include <QTimer>
#include <QVariant>

using namespace Monitor;

void ModbusClient::initialize()
{
    // QThread::started 后在工作线程创建。三个等待阶段互斥，可以共用一个计时器。
    m_poll = new QTimer(this);
    m_poll->setTimerType(Qt::PreciseTimer);
    m_deadline = new QTimer(this);
    m_deadline->setSingleShot(true);
    m_deadline->setTimerType(Qt::PreciseTimer);
    connect(m_poll, &QTimer::timeout, this, [this] { request(false); });
    connect(m_deadline, &QTimer::timeout, this, [this] {
        if (m_state == State::RetryWait)
            openDevice();
        else if (m_state == State::Connecting)
            retry(tr("连接超时"));
        else if (m_state == State::Reading)
            retry(tr("响应不完整，重新建立连接"));
    });
}

void ModbusClient::setState(State state, const QString &message)
{
    m_state = state;
    emit stateChanged(m_session, state, message);
}

void ModbusClient::reportTotals()
{
    emit totalsChanged(m_session, m_sent, m_succeeded, m_failed, m_skipped);
}

void ModbusClient::connectToDevice(quint64 session, const QString &host, int port, int intervalMs)
{
    if (m_state != State::Disconnected) return;
    m_session = session;
    m_host = host;
    m_port = port;
    m_interval = intervalMs; // 0 表示只允许手动读取
    m_sent = m_succeeded = m_failed = m_skipped = 0;
    m_recovery = {};
    reportTotals();
    openDevice();
}

void ModbusClient::openDevice()
{
    auto *device = new QModbusTcpClient(this);
    m_device = device;
    device->setConnectionParameter(QModbusDevice::NetworkAddressParameter, m_host);
    device->setConnectionParameter(QModbusDevice::NetworkPortParameter, m_port);
    device->setTimeout(1000);
    device->setNumberOfRetries(0);

    connect(device, &QModbusDevice::stateChanged, this, [this, device](QModbusDevice::State state) {
        if (device != m_device) return;
        if (state == QModbusDevice::ConnectedState) {
            m_deadline->stop();
            setState(State::Connected, m_interval ? tr("已连接，开始采集") : tr("已连接，请点击读取数据"));
            if (m_interval) {
                m_poll->start(m_interval);
                request(false);
            }
        } else if (state == QModbusDevice::UnconnectedState) {
            retry(tr("设备已断开连接"));
        }
    });
    connect(device, &QModbusDevice::errorOccurred, this, [this, device](QModbusDevice::Error error) {
        if (device == m_device && error == QModbusDevice::ConnectionError)
            retry(tr("连接错误：%1").arg(device->errorString()));
    });

    setState(State::Connecting, tr("正在连接 %1:%2").arg(m_host).arg(m_port));
    m_deadline->start(5000);
    if (!device->connectDevice() && device == m_device)
        retry(tr("连接失败：%1").arg(device->errorString()));
}

void ModbusClient::releaseDevice()
{
    m_poll->stop();
    m_deadline->stop();
    // 先移除旧连接的回调。主动关闭引发的错误和迟到响应不能再次启动重连。
    if (m_pending) {
        QObject::disconnect(m_pending.data(), nullptr, this, nullptr);
        m_pending->deleteLater();
        m_pending.clear();
    }
    if (m_device) {
        QObject::disconnect(m_device, nullptr, this, nullptr);
        m_device->disconnectDevice();
        m_device->deleteLater();
        m_device = nullptr;
    }
}

void ModbusClient::disconnectDevice()
{
    releaseDevice();
    m_state = State::Disconnected;
}

void ModbusClient::retry(const QString &reason)
{
    if (m_pending) {
        ++m_failed;
        reportTotals();
    }
    releaseDevice();
    if (!m_recovery.reserveRetry()) {
        setState(State::Disconnected, tr("%1。重连已达上限，请手动连接").arg(reason));
        return;
    }
    setState(State::RetryWait, tr("%1。%2 秒后重连（%3/%4）").arg(reason)
             .arg(Recovery::RetryDelayMs / 1000).arg(m_recovery.retries).arg(Recovery::RetryLimit));
    m_deadline->start(Recovery::RetryDelayMs);
}

void ModbusClient::request(bool manual)
{
    if (m_state == State::Reading && !manual) {
        ++m_skipped;
        reportTotals();
        return;
    }
    if (m_state != State::Connected || !m_device || m_pending) return;

    const QModbusDataUnit block(QModbusDataUnit::HoldingRegisters, StartAddress, RegisterCount);
    auto *device = m_device;
    auto *reply = device->sendReadRequest(block, UnitId);
    if (device != m_device) return; // 发送期间可能同步触发连接错误
    if (!reply) {
        retry(tr("发送失败：%1").arg(device->errorString()));
        return;
    }
    m_manual = manual;
    m_pending = reply;
    ++m_sent;
    reportTotals();
    setState(State::Reading);
    m_deadline->start(2000); // 仅兜底处理 Qt 没有完成的残缺报文
    if (reply->isFinished())
        finishRead(reply);
    else
        connect(reply, &QModbusReply::finished, this, [this, reply] { finishRead(reply); });
}

void ModbusClient::failRead(const QString &message, bool timeout)
{
    ++m_failed;
    reportTotals();
    const bool reconnect = m_recovery.recordFailure(timeout);
    const QString reason = timeout ? tr("%1（连续 %2/%3 次）").arg(message)
                                        .arg(m_recovery.timeouts).arg(Recovery::TimeoutLimit)
                                   : message;
    if (reconnect) {
        retry(reason);
    } else {
        setState(State::Connected);
        emit readFailed(m_session, reason);
    }
}

void ModbusClient::finishRead(QModbusReply *reply)
{
    if (m_pending.data() != reply) return;
    m_deadline->stop();
    m_pending.clear();
    reply->deleteLater();

    if (reply->error() == QModbusDevice::TimeoutError)
        return failRead(tr("读取超时"), true);
    if (reply->error() == QModbusDevice::ProtocolError) {
        // Qt 6.8.3 的异常功能码 0x83 可能发生符号扩展。异常响应的数据区只有一个字节。
        const auto payload = reply->rawResult().data();
        if (payload.size() != 1)
            return failRead(tr("Modbus 异常响应长度错误"));
        return failRead(tr("Modbus 异常 0x%1，请核对功能码 03 和地址 0 至 9")
                        .arg(quint8(payload.front()), 2, 16, QLatin1Char('0')));
    }
    if (reply->error() != QModbusDevice::NoError)
        return failRead(tr("读取失败：%1").arg(reply->errorString()));
    const auto unit = reply->result();
    if (!unit.isValid() || unit.values().size() != RegisterCount
        || reply->rawResult().functionCode() != QModbusResponse::ReadHoldingRegisters
        || unit.registerType() != QModbusDataUnit::HoldingRegisters
        || unit.startAddress() != StartAddress || unit.valueCount() != RegisterCount)
        return failRead(tr("响应不匹配，应返回从偏移 0 开始的 10 个保持寄存器"));

    Sample sample{m_session, QDateTime::currentMSecsSinceEpoch(), tickMs()};
    for (int i = 0; i < RegisterCount; ++i)
        sample.values[i] = unit.value(i);
    m_recovery.success();
    ++m_succeeded;
    reportTotals();
    setState(State::Connected);
    emit registersReady(sample, m_manual);
}
