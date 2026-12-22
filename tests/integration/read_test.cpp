// 从 GUI 驱动实际通信线程。测试服务只监听本机随机端口。
#include "mainwindow.h"
#include "device.h"

#include <QtTest>
#include <QTemporaryDir>
#include <QDebug>
#include <QCheckBox>
#include <QTabWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

// 只在测试程序中等待条件，正式窗口不使用等待循环。
template <class Condition>
bool until(Condition ok, int limitMs = 3500)
{
    QElapsedTimer clock;
    clock.start();
    while (!ok() && clock.elapsed() < limitMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return ok();
}

static QByteArray takeRequest(QTcpSocket *peer, int limitMs = 3500)
{
    if (!until([peer] { return peer->bytesAvailable() >= 12; }, limitMs))
        return {};
    const QByteArray frame = peer->read(12);
    return isReadRequest(frame) ? frame.left(2) : QByteArray();
}

class ReadTest : public QObject
{
    Q_OBJECT
private slots:
    void manualPollingAndRecovery();
};

void ReadTest::manualPollingAndRecovery()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QTemporaryDir data;
    QVERIFY(data.isValid());
    MainWindow window(nullptr, data.path());
    window.show();
    QCoreApplication::processEvents();
    auto *open = window.findChild<QPushButton *>("connectButton");
    auto *close = window.findChild<QPushButton *>("disconnectButton");
    auto *read = window.findChild<QPushButton *>("readButton");
    auto *port = window.findChild<QSpinBox *>("portSpin");
    auto *automatic = window.findChild<QCheckBox *>("autoCheck");
    auto *interval = window.findChild<QSpinBox *>("intervalSpin");
    auto *tabs = window.findChild<QTabWidget *>("tabWidget");
    auto *table = window.findChild<QTableWidget *>("registerTable");
    auto *log = window.findChild<QPlainTextEdit *>("logView");
    auto *status = window.findChild<QLabel *>("readStatusLabel");
    auto *state = window.findChild<QLabel *>("stateLabel");
    auto *totals = window.findChild<QLabel *>("totalsLabel");
    QVERIFY(open && close && read && port && automatic && interval && table && log);
    QVERIFY(tabs && status && state && totals);
    const auto ready = [&] { return read->isEnabled(); };
    const auto idle = [&] { return open->isEnabled() && !close->isEnabled(); };
    const auto waiting = [&] { return state->text() == QStringLiteral("等待重连"); };
    const auto pending = [&] { return server.hasPendingConnections(); };
    const auto blank = [&] {
        for (int i = 0; i < 10; ++i)
            if (table->item(i, 3)->text() != QStringLiteral("--")) return false;
        return true;
    };
    const auto logged = [&](const QString &s) { return log->toPlainText().contains(s); };

    // 第二天的行为：取消自动采集后，连接本身不会发读请求。
    QVERIFY(idle() && blank());
    automatic->setChecked(false);
    port->setValue(server.serverPort());
    open->click();
    QVERIFY(until([&] { return ready() && pending(); }));
    auto *peer = server.nextPendingConnection();
    QVERIFY(peer && !port->isEnabled() && !automatic->isEnabled() && close->isEnabled());
    QVERIFY(blank() && !until([&] { return peer->bytesAvailable() > 0; }, 130));
    for (int temperature : {36, 51}) {
        read->click();
        QVERIFY(!ready());
        read->click();
        const auto id = takeRequest(peer);
        QVERIFY(id.size() == 2 && peer->bytesAvailable() == 0);
        QVERIFY(respond(peer, id, temperature, 420));
        QVERIFY(until([&] { return ready() && table->item(0, 3)->text() == QString::number(temperature); }));
        for (int i = 1; i < 10; ++i)
            QVERIFY(table->item(i, 3)->text() == QString::number(i == 1 ? 420 : 100 + i));
        QVERIFY(status->text().contains(QStringLiteral("采样于")));
    }
    // 异常码、短帧、读超时均不能把旧值留在表格中。
    for (const auto &data : {QByteArray::fromHex("00000003018302"),
                             QByteArray::fromHex("000000050103020024"), QByteArray()}) {
        const int before = log->blockCount();
        read->click();
        const auto id = takeRequest(peer);
        QVERIFY(id.size() == 2);
        if (!data.isEmpty()) peer->write(id + data);
        QVERIFY(until([&] { return ready() && blank() && log->blockCount() > before
                                  && status->text() == QStringLiteral("数据无效"); }));
    }
    QVERIFY(logged("0x02") && logged("超时"));
    read->click();
    QVERIFY(takeRequest(peer).size() == 2);
    close->click();
    QVERIFY(idle() && blank() && port->isEnabled() && !ready());

    // 100 ms 模式：服务端暂停 350 ms，只允许一个在途请求。
    automatic->setChecked(true);
    interval->setValue(100);
    open->click();
    QVERIFY(until(pending));
    peer = server.nextPendingConnection();
    QVERIFY(peer);
    const auto first = takeRequest(peer);
    QVERIFY(first.size() == 2);
    tabs->setCurrentIndex(1);
    QVERIFY(!until([&] { return peer->bytesAvailable() > 0; }, 350));
    QVERIFY(!totals->text().endsWith("跳过 0") && !ready());
    log->clear();
    QVERIFY(respond(peer, first, 50, 499));
    QVERIFY(until([&] { return table->item(0, 5)->text() == QStringLiteral("预警"); }));
    QVERIFY(table->item(1, 5)->text() == QStringLiteral("正常"));
    QVERIFY(respond(peer, takeRequest(peer), 55, 700));
    QVERIFY(until([&] { return table->item(1, 5)->text() == QStringLiteral("高告警"); }));
    QVERIFY(log->toPlainText().count("预警") == 1);
    QVERIFY(respond(peer, takeRequest(peer), 36, 420));
    QVERIFY(until([&] { return log->toPlainText().count("恢复正常") == 2; }));

    // 迟到的旧事务不能完成下一次请求。连续 3 次超时后应该等待重连。
    const auto late = takeRequest(peer);
    QVERIFY(late.size() == 2);
    QVERIFY(until([&] { return blank() && logged("连续 1/3"); }));
    QVERIFY(takeRequest(peer).size() == 2);
    QVERIFY(respond(peer, late, 99, 999));
    QVERIFY(until([&] { return logged("连续 2/3"); }) && blank());
    QVERIFY(takeRequest(peer).size() == 2);
    QVERIFY(until(waiting) && blank() && logged("连续 3/3"));
    QVERIFY(until(pending, 5000));
    peer = server.nextPendingConnection();
    QVERIFY(peer && respond(peer, takeRequest(peer), 42, 420));
    QVERIFY(until([&] { return table->item(0, 3)->text() == "42"; }));
    QVERIFY(logged("[INFO] 采集恢复"));

    // 再次掉线时应重获完整预算。主动断开则必须取消计时器。
    log->clear();
    peer->abort();
    QVERIFY(until(waiting) && logged("（1/3）") && blank());
    close->click();
    QVERIFY(idle() && !until(pending, 3500));
    server.close();
    log->clear();
    open->click();
    QVERIFY(until(idle, 22000) && blank() && logged("重连已达上限"));
    QCOMPARE(log->toPlainText().count("秒后重连"), 3);
    QCOMPARE(log->toPlainText().count("[WARNING]"), 3);
    QCOMPARE(log->toPlainText().count("[ERROR]"), 1);
    qInfo() << "PASS: manual, polling, faults, alarm transitions, delayed reply, reconnect, stop, retry limit";
}
QTEST_MAIN(ReadTest)
#include "read_test.moc"
