// 本机界面回归检查。测试中不连接任何设备，不需要模拟器。
#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QTemporaryDir>
#include <QDebug>
#include <QCheckBox>
#include "trendwidget.h"
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTabWidget>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "FAIL" << __LINE__ << #condition; return 1; \
} } while (false)

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QTemporaryDir data;
    CHECK(data.isValid());
    MainWindow window(nullptr, data.path());
    window.show();
    app.processEvents();

    auto *tabs = window.findChild<QTabWidget *>("tabWidget");
    auto *log = window.findChild<QPlainTextEdit *>("logView");
    auto *splitter = window.findChild<QSplitter *>("splitter");
    auto *table = window.findChild<QTableWidget *>("registerTable");
    auto *clearButton = window.findChild<QPushButton *>("clearLogButton");
    auto *clearAction = window.findChild<QAction *>("actionClear");
    auto *exitAction = window.findChild<QAction *>("actionExit");
    auto *autoCheck = window.findChild<QCheckBox *>("autoCheck");
    auto *interval = window.findChild<QSpinBox *>("intervalSpin");
    auto *chart = window.findChild<TrendWidget *>("trendWidget");
    auto *openButton = window.findChild<QPushButton *>("connectButton");
    auto *closeButton = window.findChild<QPushButton *>("disconnectButton");
    auto *readButton = window.findChild<QPushButton *>("readButton");
    auto *ip = window.findChild<QLineEdit *>("ipEdit");
    auto *port = window.findChild<QSpinBox *>("portSpin");
    auto *apply = window.findChild<QPushButton *>("applyButton");
    auto *endpoint = window.findChild<QLabel *>("endpointLabel");
    CHECK(tabs && log && splitter && table && clearButton && clearAction && exitAction);
    CHECK(ip && port && apply && endpoint && chart && autoCheck && interval);
    CHECK(autoCheck->isChecked() && interval->value() == 1000);
    autoCheck->click();
    CHECK(!interval->isEnabled());
    autoCheck->click();
    CHECK(interval->isEnabled() && interval->minimum() == 100);
    CHECK(openButton && closeButton && readButton);
    CHECK(openButton->isEnabled() && !closeButton->isEnabled() && !readButton->isEnabled());
    CHECK(tabs->count() == 3 && tabs->currentIndex() == 0);
    CHECK(splitter->orientation() == Qt::Vertical && splitter->count() == 2);
    CHECK(log->isReadOnly() && !tabs->isAncestorOf(log));
    CHECK(log->toPlainText().contains(QStringLiteral("系统启动成功")));
    CHECK(table->rowCount() == 10 && table->columnCount() == 6);
    for (int i = 0; i < 10; ++i) {
        CHECK(table->item(i, 0) && table->item(i, 0)->text() == QString::number(i));
        CHECK(table->item(i, 1)->text() == QString::number(40001 + i));
        CHECK(table->item(i, 3) && table->item(i, 3)->text() == QStringLiteral("--"));
    }

    for (int i : {1, 2, 0, 2}) {
        const int before = log->blockCount();
        tabs->setCurrentIndex(i);
        app.processEvents();
        CHECK(log->isVisible() && log->blockCount() == before + 1);
        const QString last = log->toPlainText().section(QLatin1Char('\n'), -1);
        CHECK(last.contains(tabs->tabText(i)));
        CHECK(last.contains(QStringLiteral("第 %1 页").arg(i + 1)));
        tabs->setCurrentIndex(i);
        CHECK(log->blockCount() == before + 1);
    }

    clearButton->click();
    CHECK(log->toPlainText().isEmpty());
    port->setValue(1502);
    apply->click();
    CHECK(endpoint->text() == QStringLiteral("127.0.0.1:1502"));
    ip->setText(QStringLiteral("300.0.0.1"));
    port->setValue(1234);
    apply->click();
    CHECK(endpoint->text() == QStringLiteral("127.0.0.1:1502"));
    openButton->click();
    CHECK(openButton->isEnabled() && !closeButton->isEnabled());
    CHECK(log->toPlainText().contains(QStringLiteral("地址格式错误")));
    clearAction->trigger();
    CHECK(log->toPlainText().isEmpty());
    window.resize(650, 520);
    app.processEvents();
    CHECK(tabs->isVisible() && log->isVisible() && apply->isVisible());
    exitAction->trigger();
    CHECK(!window.isVisible());
    qInfo() << "PASS: demo UI";
    return 0;
}
