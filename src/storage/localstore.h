#pragma once
#include <QDateTime>
#include <QString>

struct DeviceSettings {
    QString host;
    int port;
    int intervalMs;
    bool automatic;
    bool isValid() const;
    QString endpoint() const { return QStringLiteral("%1:%2").arg(host).arg(port); }
};

enum class Severity { Info, Warning, Error };

// 单独管理本地文件。测试时传入临时目录，避免读写真实配置。
class LocalStore
{
public:
    explicit LocalStore(const QString &directory = {});
    const QString &directory() const { return root; }
    bool load(DeviceSettings &settings) const;
    bool save(const DeviceSettings &settings) const;
    static QString logLine(Severity level, const QString &text, const QDateTime &when);
    bool append(const QString &line, const QDate &day) const;
private:
    QString root;
};
