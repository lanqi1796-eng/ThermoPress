#pragma once
#include "monitoring.h"
#include <QColor>
#include <QWidget>

// 表格、曲线图例和日志共用等级名称和颜色。
struct LevelStyle { QString text; QColor color; };
LevelStyle styleFor(Monitor::Level level);

// Designer 中将 chartPage 里的 QWidget 提升为本类，由 setupUi 创建。
class TrendWidget final : public QWidget
{
    Q_OBJECT
public:
    explicit TrendWidget(QWidget *parent = nullptr);
    void append(const Monitor::Sample &sample);
    void invalidate();
    void clear();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Monitor::History history;
};
