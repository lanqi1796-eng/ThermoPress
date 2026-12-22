#pragma once
#include <QTcpServer>
#include <QTcpSocket>
#include <QHostAddress>
#include <QPointer>

inline bool isReadRequest(const QByteArray &frame)
{
    return frame.size() == 12 && frame.mid(2) == QByteArray::fromHex("0000000601030000000a");
}

inline bool respond(QTcpSocket *peer, const QByteArray &id, int temp, int pressure)
{
    QByteArray response = id + QByteArray::fromHex(
        "00000017010314002401a40066006700680069006a006b006c006d");
    response[9] = char(temp >> 8);
    response[10] = char(temp);
    response[11] = char(pressure >> 8);
    response[12] = char(pressure);
    return id.size() == 2 && peer->write(response) == response.size();
}

// 测试设备只接受本机连接。直接校验 12 字节 FC03 请求并回显事务号。
class TestDevice : public QTcpServer
{
public:
    int temperature = 36, pressure = 420;
    int reads = 0, connections = 0, errors = 0;
    QPointer<QTcpSocket> current;
    TestDevice()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *s = nextPendingConnection();
            ++connections;
            current = s;
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            auto receive = [this, s] {
                while (s->bytesAvailable() >= 12) {
                    const auto frame = s->read(12);
                    if (!isReadRequest(frame) || !respond(s, frame.left(2), temperature, pressure))
                        ++errors;
                    else
                        ++reads;
                }
            };
            connect(s, &QTcpSocket::readyRead, this, receive);
            receive();
        });
    }
};
