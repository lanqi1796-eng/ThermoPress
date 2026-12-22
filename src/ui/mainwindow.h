#pragma once
#include "localstore.h"
#include "modbusclient.h"
#include <QMainWindow>
#include <QThread>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow final : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr, const QString &dataDir = {});
    ~MainWindow() override;

signals:
    void connectRequested(quint64 session, const QString &host, int port, int intervalMs);
    void disconnectRequested();
    void readRequested();

private:
    void setupTable();
    void bindClient();
    DeviceSettings formSettings() const;
    void restoreSettings();
    void applySettings(bool connectNow);
    void updateControls(ModbusClient::State state, const QString &message = {});
    void showRegisters(const Monitor::Sample &sample, bool manual);
    void clearReadings(const QString &status);
    void appendLog(const QString &message, Severity level = Severity::Info,
                   const QDateTime &time = QDateTime::currentDateTime());
    void notifyUser(const QString &message, Severity level = Severity::Info);

    Ui::MainWindow *ui;
    LocalStore store;
    QThread workerThread;
    ModbusClient *client;
    quint64 session = 0;
    bool valid = false, logFailed = false;
    QString lastError;
    std::array<Monitor::Level, Monitor::ChannelCount> lastLevels{};
};
