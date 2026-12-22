#include "mainwindow.h"
#include "device.h"
#include <QtTest>
#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>

static QString contents(const QString &name)
{
    QFile f(name);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

class StorageTest : public QObject
{
    Q_OBJECT
private slots:
    void restart()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString ini = dir.filePath("settings.ini");
        {
            MainWindow w(nullptr, dir.path());
            QVERIFY(!QFile::exists(ini));
            auto *ip = w.findChild<QLineEdit *>("ipEdit");
            ip->setText("127.0.0.2");
            w.findChild<QSpinBox *>("portSpin")->setValue(1502);
            w.findChild<QSpinBox *>("intervalSpin")->setValue(800);
            w.findChild<QCheckBox *>("autoCheck")->setChecked(false);
            w.findChild<QPushButton *>("applyButton")->click();
            const auto saved = contents(ini);
            QVERIFY(saved.contains("127.0.0.2"));
            ip->setText("300.0.0.1");
            QSignalSpy attempts(&w, &MainWindow::connectRequested);
            w.findChild<QPushButton *>("connectButton")->click();
            QCOMPARE(attempts.count(), 0);
            QCOMPARE(contents(ini), saved);
            w.findChild<QPushButton *>("clearLogButton")->click();
            QVERIFY(w.findChild<QPlainTextEdit *>("logView")->toPlainText().isEmpty());
            const auto logs = QDir(dir.filePath("logs")).entryList({"*.log"}, QDir::Files);
            QVERIFY(!logs.isEmpty());
            QVERIFY(contents(dir.filePath("logs/" + logs.last())).contains("[WARNING] 地址格式错误"));
        }
        MainWindow w(nullptr, dir.path());
        QCOMPARE(w.findChild<QLabel *>("endpointLabel")->text(), QString("127.0.0.2:1502"));
        QCOMPARE(w.findChild<QSpinBox *>("intervalSpin")->value(), 800);
        QVERIFY(!w.findChild<QCheckBox *>("autoCheck")->isChecked());
        QVERIFY(!w.findChild<QSpinBox *>("intervalSpin")->isEnabled());
        QVERIFY(w.findChild<QPushButton *>("connectButton")->isEnabled());
    }

    void corruptSettings()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        LocalStore store(dir.path());
        DeviceSettings config{"127.0.0.1", 502, 1000, true};
        QFile ini(dir.filePath("settings.ini"));
        QVERIFY(ini.open(QIODevice::WriteOnly));
        ini.write("[device]\nhost=127.0.0.2\nport=1502\nintervalMs=0\nautomatic=false\n");
        ini.close();
        QVERIFY(!store.load(config));
        QCOMPARE(config.host, QString("127.0.0.1"));
        QVERIFY(!store.save({"1.2.3.4", 65536, 1000, true}));
        QVERIFY(!store.save({"1.2.3.4", 1502, 10001, true}));
        QVERIFY(store.save(config));
        QVERIFY(store.load(config));
        QCOMPARE(config.port, 502);
    }

    void dailyLogAndIOError()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        LocalStore store(dir.path());
        const QDateTime at(QDate(2026, 12, 31), QTime(23, 59, 59, 980));
        const auto first = LocalStore::logLine(Severity::Info, "采集开始", at);
        const auto second = LocalStore::logLine(Severity::Warning, "模拟\n预警", at);
        const auto third = LocalStore::logLine(Severity::Error, "读取超时", at.addMSecs(100));
        QVERIFY(store.append(first, at.date()));
        QVERIFY(store.append(second, at.date()));
        QVERIFY(store.append(third, at.date().addDays(1)));
        const auto old = dir.filePath("logs/2026-12-31.log");
        QCOMPARE(contents(old), first + "\n" + second + "\n");
        QVERIFY(contents(old).contains("[WARNING] 模拟 预警"));
        QVERIFY(contents(dir.filePath("logs/2027-01-01.log")).contains("[ERROR] 读取超时"));
        // 普通文件不能作为目录，用它验证不可写时的降级和一次性提示。
        MainWindow w(nullptr, old);
        w.findChild<QPushButton *>("applyButton")->click();
        const auto log = w.findChild<QPlainTextEdit *>("logView")->toPlainText();
        QCOMPARE(log.count("日志写入失败"), 1);
        QVERIFY(log.contains("参数无法写入磁盘"));
        QCOMPARE(contents(old), first + "\n" + second + "\n");
    }

    void realAlarmTransitions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        TestDevice device;
        QVERIFY(device.listen(QHostAddress::LocalHost, 0));
        MainWindow w(nullptr, dir.path());
        w.findChild<QSpinBox *>("portSpin")->setValue(device.serverPort());
        w.findChild<QSpinBox *>("intervalSpin")->setValue(100);
        auto *table = w.findChild<QTableWidget *>("registerTable");
        auto *log = w.findChild<QPlainTextEdit *>("logView");
        device.temperature = 49;
        device.pressure = 499;
        w.findChild<QPushButton *>("connectButton")->click();
        QTRY_COMPARE(table->item(0, 5)->text(), QString("正常"));
        device.temperature = 50;
        device.pressure = 500;
        QTRY_COMPARE(log->toPlainText().count("[WARNING]"), 2);
        device.temperature = 69;
        device.pressure = 699;
        QTRY_COMPARE(table->item(1, 3)->text(), QString("699"));
        QCOMPARE(log->toPlainText().count("[WARNING]"), 2);
        device.temperature = 70;
        device.pressure = 700;
        QTRY_COMPARE(log->toPlainText().count("[ERROR]"), 2);
        device.temperature = 36;
        device.pressure = 420;
        QTRY_COMPARE(log->toPlainText().count("恢复正常"), 2);
        const auto logDir = QDir(dir.filePath("logs"));
        QString disk;
        for (const auto &f : logDir.entryList({"*.log"}, QDir::Files))
            disk += contents(logDir.filePath(f));
        QCOMPARE(disk, log->toPlainText() + "\n");
        DeviceSettings saved{};
        QVERIFY(LocalStore(dir.path()).load(saved));
        QCOMPARE(saved.port, int(device.serverPort()));
        QCOMPARE(saved.intervalMs, 100);
        QVERIFY(saved.automatic);
    }

    void exitWhileWaiting()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        for (int i = 0; i < 5; ++i) {
            MainWindow w(nullptr, dir.path());
            w.findChild<QSpinBox *>("portSpin")->setValue(server.serverPort());
            w.findChild<QPushButton *>("connectButton")->click();
            QTRY_VERIFY(server.hasPendingConnections());
            auto *socket = server.nextPendingConnection();
            QTRY_VERIFY(socket->bytesAvailable() >= 12);
            // 保留未应答请求，直接析构窗口，验证工作线程可以正常停止。
        }
    }
};
QTEST_MAIN(StorageTest)
#include "storage_test.moc"
