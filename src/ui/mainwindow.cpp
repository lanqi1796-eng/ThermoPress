#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QDesktopServices>
#include <QDir>
#include <QHeaderView>
#include <QUrl>
#include <QStringList>

using namespace Monitor;
using State = ModbusClient::State;
namespace {
constexpr int ValueColumn = 3, StatusColumn = 5; // 与 Designer 中的原始值列、状态列对应
}

MainWindow::MainWindow(QWidget *parent, const QString &dataDir)
    : QMainWindow(parent), ui(new Ui::MainWindow), store(dataDir), client(new ModbusClient)
{
    ui->setupUi(this);
    ui->splitter->setSizes({480, 145});
    ui->unitLabel->setText(tr("设备 ID  %1").arg(UnitId));
    setupTable();
    bindClient();

    // 静态控件、清空日志、退出和周期框联动由 Designer 管理。
    connect(ui->tabWidget, &QTabWidget::currentChanged, this, [this](int i) {
        if (i >= 0)
            appendLog(tr("切换到第 %1 页（%2）").arg(i + 1).arg(ui->tabWidget->tabText(i)));
    });
    connect(ui->applyButton, &QPushButton::clicked, this, [this] { applySettings(false); });
    connect(ui->ipEdit, &QLineEdit::returnPressed, this, [this] { applySettings(false); });
    connect(ui->connectButton, &QPushButton::clicked, this, [this] { applySettings(true); });
    connect(ui->actionDataFolder, &QAction::triggered, this, [this] {
        const auto &path = store.directory();
        if (path.isEmpty() || !QDir().mkpath(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            notifyUser(tr("无法打开数据目录 %1").arg(path), Severity::Error);
    });
    connect(ui->disconnectButton, &QPushButton::clicked, this, [this] {
        ++session; // 已排入 GUI 事件队列的旧响应也必须失效。
        emit disconnectRequested();
        updateControls(State::Disconnected, tr("已主动断开，停止采集和重连"));
    });
    connect(ui->readButton, &QPushButton::clicked, this, [this] {
        ui->readButton->setEnabled(false);
        emit readRequested();
    });

    appendLog(tr("系统启动成功"));
    restoreSettings();
    updateControls(State::Disconnected, tr("未连接，请检查参数后点击“连接设备”"));
}

void MainWindow::bindClient()
{
    qRegisterMetaType<Sample>();
    qRegisterMetaType<State>();
    client->moveToThread(&workerThread);
    connect(&workerThread, &QThread::started, client, &ModbusClient::initialize);
    connect(&workerThread, &QThread::finished, client, &QObject::deleteLater);
    connect(this, &MainWindow::connectRequested, client, &ModbusClient::connectToDevice);
    connect(this, &MainWindow::disconnectRequested, client, &ModbusClient::disconnectDevice);
    connect(this, &MainWindow::readRequested, client, &ModbusClient::readOnce);
    connect(client, &ModbusClient::registersReady, this, &MainWindow::showRegisters);
    connect(client, &ModbusClient::stateChanged, this, [this](quint64 id, State state, const QString &msg) {
        if (id != session) return;
        // 通信层只有在重连耗尽时上报 Disconnected，主动断开由按钮处理。
        if (state == State::Disconnected) {
            updateControls(state);
            notifyUser(msg, Severity::Error);
        } else {
            updateControls(state, msg);
        }
    });
    connect(client, &ModbusClient::readFailed, this, [this](quint64 id, const QString &msg) {
        if (id != session || msg == lastError) return;
        lastError = msg;
        clearReadings(tr("数据无效"));
        notifyUser(msg, Severity::Error);
    });
    connect(client, &ModbusClient::totalsChanged, this,
            [this](quint64 id, int sent, int ok, int failed, int skipped) {
        if (id == session)
            ui->totalsLabel->setText(tr("发送 %1   成功 %2   失败 %3   跳过 %4")
                                     .arg(sent).arg(ok).arg(failed).arg(skipped));
    });
    workerThread.start();
}

MainWindow::~MainWindow()
{
    // 只在退出时等待。工作线程的停止过程不依赖主线程处理任何信号。
    if (workerThread.isRunning()) {
        QMetaObject::invokeMethod(client, &ModbusClient::disconnectDevice, Qt::BlockingQueuedConnection);
        workerThread.quit();
        workerThread.wait();
    }
    delete ui;
}

void MainWindow::setupTable()
{
    auto *table = ui->registerTable;
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setRowCount(RegisterCount);
    for (int i = 0; i < RegisterCount; ++i) {
        const int offset = StartAddress + i;
        const auto *spec = i < ChannelCount ? &channels[i] : nullptr;
        const QStringList cells{QString::number(offset), QString::number(40001 + offset),
            spec ? QString::fromUtf8(spec->name) : tr("预留"), QString(),
            spec ? QString::fromUtf8(spec->unit) : QStringLiteral("--"), QString()};
        for (int col = 0; col < cells.size(); ++col) {
            auto *item = new QTableWidgetItem(cells.at(col));
            item->setTextAlignment(Qt::AlignCenter);
            table->setItem(i, col, item);
        }
    }
}

void MainWindow::appendLog(const QString &message, Severity level, const QDateTime &time)
{
    const auto line = LocalStore::logLine(level, message, time);
    ui->logView->appendPlainText(line);
    const bool failed = !store.append(line, time.date());
    // 写盘失败只在界面提示一次，避免递归写日志。
    if (failed && !logFailed)
        ui->logView->appendPlainText(LocalStore::logLine(Severity::Error,
            tr("日志写入失败，请检查目录 %1").arg(store.directory()), time));
    logFailed = failed;
}

void MainWindow::notifyUser(const QString &message, Severity level)
{
    ui->statusbar->showMessage(message);
    appendLog(message, level);
}

DeviceSettings MainWindow::formSettings() const
{
    return {ui->ipEdit->text().trimmed(), ui->portSpin->value(),
            ui->intervalSpin->value(), ui->autoCheck->isChecked()};
}

void MainWindow::restoreSettings()
{
    auto config = formSettings();
    if (!store.load(config))
        appendLog(tr("配置损坏或无法读取，已使用默认值"), Severity::Warning);
    ui->ipEdit->setText(config.host);
    ui->portSpin->setValue(config.port);
    ui->intervalSpin->setValue(config.intervalMs);
    ui->autoCheck->setChecked(config.automatic);
    ui->endpointLabel->setText(config.endpoint());
}

void MainWindow::applySettings(bool connectNow)
{
    if (!ui->configPage->isEnabled()) return;
    const auto config = formSettings();
    if (!config.isValid()) {
        ui->tabWidget->setCurrentWidget(ui->configPage);
        ui->settingsHint->setText(tr("请输入有效的 IPv4 地址，例如 127.0.0.1。"));
        ui->ipEdit->setFocus();
        ui->ipEdit->selectAll();
        appendLog(tr("地址格式错误，保留上一次的参数"), Severity::Warning);
        return;
    }
    ui->ipEdit->setText(config.host);
    ui->endpointLabel->setText(config.endpoint());
    const bool saved = store.save(config);
    ui->settingsHint->setText(saved ? tr("参数已保存，下次启动时自动载入。")
                                    : tr("参数无法写入磁盘，本次运行仍可使用。"));
    if (!saved) appendLog(ui->settingsHint->text(), Severity::Error);
    if (!connectNow) {
        appendLog(tr("已应用设备地址 %1").arg(config.endpoint()));
        return;
    }
    ui->trendWidget->clear();
    lastLevels = {};
    lastError.clear();
    updateControls(State::Connecting);
    ++session;
    emit connectRequested(session, config.host, config.port, config.automatic ? config.intervalMs : 0);
}

void MainWindow::updateControls(State state, const QString &message)
{
    const bool offline = state == State::Disconnected;
    ui->connectButton->setEnabled(offline);
    ui->disconnectButton->setEnabled(!offline);
    ui->readButton->setEnabled(state == State::Connected);
    ui->configPage->setEnabled(offline);

    switch (state) {
    case State::Disconnected:
        ui->stateLabel->setText(tr("未连接"));
        clearReadings(tr("未读取"));
        break;
    case State::Connecting:
        ui->stateLabel->setText(tr("连接中"));
        break;
    case State::RetryWait:
        lastError = message;
        ui->stateLabel->setText(tr("等待重连"));
        clearReadings(tr("数据无效"));
        break;
    case State::Connected:
    case State::Reading:
        ui->stateLabel->setText(state == State::Reading && !ui->autoCheck->isChecked()
                                    ? tr("读取中") : tr("已连接"));
        break; // 请求在途时保留上一次有效读数，避免每秒闪烁。
    }
    if (!message.isEmpty()) notifyUser(message, state == State::RetryWait ? Severity::Warning : Severity::Info);
}

void MainWindow::clearReadings(const QString &status)
{
    valid = false;
    ui->trendWidget->invalidate();
    for (int row = 0; row < RegisterCount; ++row) {
        ui->registerTable->item(row, ValueColumn)->setText(QStringLiteral("--"));
        if (row < ChannelCount) {
            auto *cell = ui->registerTable->item(row, StatusColumn);
            cell->setText(QStringLiteral("--"));
            cell->setBackground(QBrush());
            cell->setForeground(QBrush());
        }
    }
    ui->readStatusLabel->setText(status);
}

void MainWindow::showRegisters(const Sample &sample, bool manual)
{
    if (sample.session != session) return;
    auto *table = ui->registerTable;
    for (int row = 0; row < RegisterCount; ++row)
        table->item(row, ValueColumn)->setText(QString::number(sample.values[row]));

    const auto time = QDateTime::fromMSecsSinceEpoch(sample.timestampMs);
    ui->readStatusLabel->setText(tr("采样于 %1").arg(time.toString("HH:mm:ss.zzz")));
    ui->trendWidget->append(sample);
    QStringList readings;
    for (int i = 0; i < ChannelCount; ++i) {
        const auto level = sample.level(i);
        const auto style = styleFor(level);
        auto *cell = table->item(i, StatusColumn);
        cell->setText(style.text);
        cell->setForeground(QBrush(Qt::black));
        cell->setBackground(QBrush(style.color.lighter(155)));
        const auto &spec = channels[i];
        const QString value = tr("%1 %2 %3").arg(QString::fromUtf8(spec.name))
                              .arg(sample.values[i]).arg(QString::fromUtf8(spec.unit));
        readings << value;
        if (lastLevels[i] != level) {
            const QString change = level == Level::Normal ? tr("恢复正常") : style.text;
            const auto severity = level == Level::High ? Severity::Error :
                                  level == Level::Warning ? Severity::Warning : Severity::Info;
            appendLog(tr("%1，%2").arg(value, change), severity, time);
            lastLevels[i] = level;
        }
    }
    const QString summary = readings.join(QStringLiteral("，"));
    ui->statusbar->showMessage(summary);
    if (!lastError.isEmpty())
        appendLog(tr("采集恢复，%1").arg(summary), Severity::Info, time);
    else if (manual || !valid)
        appendLog(tr("读取成功，%1").arg(summary), Severity::Info, time);
    lastError.clear();
    valid = true;
}
