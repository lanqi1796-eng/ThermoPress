#include "localstore.h"
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QSettings>
#include <QStandardPaths>

bool DeviceSettings::isValid() const
{
    QHostAddress ip;
    return ip.setAddress(host) && ip.protocol() == QAbstractSocket::IPv4Protocol
           && ip.toString() == host && port >= 1 && port <= 65535
           && intervalMs >= 100 && intervalMs <= 10000;
}

LocalStore::LocalStore(const QString &directory)
    : root(directory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                               : directory)
{
}

bool LocalStore::load(DeviceSettings &settings) const
{
    if (root.isEmpty()) return false;
    const auto path = QDir(root).filePath("settings.ini");
    if (!QFile::exists(path)) return true;
    QSettings file(path, QSettings::IniFormat);
    const auto mode = file.value("device/automatic").toString().toLower();
    const DeviceSettings saved{file.value("device/host").toString(),
                               file.value("device/port").toInt(),
                               file.value("device/intervalMs").toInt(), mode == "true"};
    // 整组验证后再赋值。文件损坏时保留 Designer 的默认值。
    if (file.status() != QSettings::NoError || !saved.isValid()
        || (mode != "true" && mode != "false")) return false;
    settings = saved;
    return true;
}

bool LocalStore::save(const DeviceSettings &settings) const
{
    if (!settings.isValid() || root.isEmpty() || !QDir().mkpath(root)) return false;
    QSettings file(QDir(root).filePath("settings.ini"), QSettings::IniFormat);
    file.setValue("device/host", settings.host);
    file.setValue("device/port", settings.port);
    file.setValue("device/intervalMs", settings.intervalMs);
    file.setValue("device/automatic", settings.automatic);
    file.sync();
    return file.status() == QSettings::NoError;
}

QString LocalStore::logLine(Severity level, const QString &text, const QDateTime &when)
{
    const auto tag = level == Severity::Error ? "ERROR" : level == Severity::Warning ? "WARNING" : "INFO";
    return QStringLiteral("[%1] [%2] %3").arg(when.toString("yyyy-MM-dd HH:mm:ss.zzz"),
                                           QString::fromLatin1(tag), text.simplified());
}

bool LocalStore::append(const QString &line, const QDate &day) const
{
    if (root.isEmpty() || !QDir(root).mkpath("logs")) return false;
    QFile file(QDir(root).filePath("logs/" + day.toString(Qt::ISODate) + ".log"));
    const auto bytes = line.toUtf8() + '\n';
    return file.open(QIODevice::WriteOnly | QIODevice::Append)
           && file.write(bytes) == bytes.size() && file.flush();
}
