#include "device.h"
#include "mainwindow.h"
#include <QtTest>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>

class FlowTest : public QObject
{
    Q_OBJECT
private slots:
    void cycles()
    {
        QTemporaryDir data;
        QVERIFY(data.isValid());
        TestDevice device;
        QVERIFY(device.listen(QHostAddress::LocalHost, 0));
        MainWindow window(nullptr, data.path());
        window.show();
        auto *open = window.findChild<QPushButton *>("connectButton");
        auto *stop = window.findChild<QPushButton *>("disconnectButton");
        auto *table = window.findChild<QTableWidget *>("registerTable");
        window.findChild<QSpinBox *>("portSpin")->setValue(device.serverPort());
        for (int i = 0; i < 10; ++i) {
            device.temperature = 20 + i;
            open->click();
            QTRY_COMPARE(table->item(0, 3)->text(), QString::number(20 + i));
            QCOMPARE(table->item(9, 3)->text(), QString("109"));
            stop->click();
            QTRY_VERIFY(!device.current);
            QCOMPARE(table->item(0, 3)->text(), QString("--"));
        }
        QCOMPARE(device.connections, 10);
        QCOMPARE(device.errors, 0);
        QCOMPARE(device.reads, 10);
    }

    void stability()
    {
        const int seconds = qEnvironmentVariableIntValue("DEMO_SOAK_SECONDS");
        if (seconds < 5) QSKIP("Set DEMO_SOAK_SECONDS=1800 for the 30 minute run");
        QTemporaryDir data;
        QVERIFY(data.isValid());
        TestDevice device;
        QVERIFY(device.listen(QHostAddress::LocalHost, 0));
        MainWindow window(nullptr, data.path());
        window.show();
        auto *table = window.findChild<QTableWidget *>("registerTable");
        auto *tabs = window.findChild<QTabWidget *>("tabWidget");
        auto *totals = window.findChild<QLabel *>("totalsLabel");
        auto *log = window.findChild<QPlainTextEdit *>("logView");
        window.findChild<QSpinBox *>("portSpin")->setValue(device.serverPort());
        QElapsedTimer timer;
        timer.start();
        window.findChild<QPushButton *>("connectButton")->click();
        QTRY_COMPARE(table->item(0, 3)->text(), QString("36"));
        qInfo() << "Qt" << qVersion() << "sampling 1000 ms" << QDateTime::currentDateTime().toString(Qt::ISODate);
        int next = 0;
        while (timer.elapsed() < seconds * 1000LL) {
            const int elapsed = int(timer.elapsed() / 1000);
            if (elapsed >= next) {
                tabs->setCurrentIndex((next / 5) % 3);
                device.temperature = 36 + (next / 5) % 40;
                if (next % 60 == 0) qInfo() << elapsed << totals->text() << "rows" << log->blockCount();
                next += 5;
            }
            QVERIFY2(device.reads >= elapsed - 2, "采集中断");
            QVERIFY2(device.reads <= elapsed + 2, "可能存在多重轮询");
            QTest::qWait(100);
        }
        QTRY_COMPARE_WITH_TIMEOUT(totals->text(),
            QString("发送 %1   成功 %1   失败 0   跳过 0").arg(device.reads), 800);
        const int count = device.reads;
        window.findChild<QPushButton *>("disconnectButton")->click();
        QTRY_VERIFY(!device.current);
        QTest::qWait(1200);
        QCOMPARE(device.reads, count);
        QCOMPARE(device.connections, 1);
        QCOMPARE(device.errors, 0);
        QVERIFY(log->blockCount() <= 500);
        qInfo() << "complete" << seconds << "s" << totals->text()
                << QDateTime::currentDateTime().toString(Qt::ISODate);
    }
};
QTEST_MAIN(FlowTest)
#include "flow_test.moc"
