#include "trendwidget.h"
#include <QPainter>
#include <QTimer>
#include <algorithm>

using namespace Monitor;

LevelStyle styleFor(Level level)
{
    switch (level) {
    case Level::Warning: return {QStringLiteral("预警"), QColor(226, 168, 12)};
    case Level::High:    return {QStringLiteral("高告警"), QColor(214, 55, 55)};
    default:             return {QStringLiteral("正常"), QColor(28, 151, 89)};
    }
}

TrendWidget::TrendWidget(QWidget *parent) : QWidget(parent)
{
    // 即使断线或切到别页，也要让过期数据离开时间窗口。
    auto *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, [this] {
        if (history.points.empty()) return;
        history.prune(tickMs());
        update();
    });
    clock->start(1000);
}

void TrendWidget::append(const Sample &sample)
{
    history.append(sample);
    update();
}

void TrendWidget::invalidate()
{
    history.valid = false;
    update();
}

void TrendWidget::clear()
{
    history = {};
    update();
}

void TrendWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto now = tickMs();
    history.prune(now);
    const int line = fontMetrics().height() + 3;
    const int h = height() / ChannelCount;
    const QColor text = palette().color(QPalette::WindowText);

    // 两个面板共享时间轴和采样点，各自计算纵轴与告警等级。
    for (int i = 0; i < ChannelCount; ++i) {
        const auto &spec = channels[i];
        const QRect title(8, i * h, width() - 16, line);
        const QRectF area(55, title.bottom() + 6, width() - 85, h - 2 * line - 15);
        if (area.height() < 1 || area.width() < 1) return;
        int peak = spec.high;
        for (const auto &point : history.points)
            peak = std::max(peak, int(point.sample.values[i]));
        const int top = (peak * 11 / 10 + 9) / 10 * 10;
        const auto y = [&](int v) { return area.bottom() - v * area.height() / top; };

        QString current = QStringLiteral("--");
        QColor marker = palette().color(QPalette::Mid);
        if (history.valid && !history.points.empty()) {
            const auto &last = history.points.back().sample;
            const auto style = styleFor(last.level(i));
            current = tr("%1  %2").arg(last.values[i]).arg(style.text);
            marker = style.color;
        }
        p.setPen(text);
        p.drawText(title.adjusted(18, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("%1 (%2)   %3").arg(QString::fromUtf8(spec.name), QString::fromUtf8(spec.unit), current));
        p.drawText(title, Qt::AlignRight | Qt::AlignVCenter,
                   tr("预警 ≥ %1    高告警 ≥ %2").arg(spec.warning).arg(spec.high));
        p.setPen(Qt::NoPen);
        p.setBrush(marker);
        p.drawEllipse(QPointF(title.left() + 5, title.center().y()), 5, 5);
        p.fillRect(area, palette().base());
        p.setBrush(Qt::NoBrush);
        p.setPen(palette().color(QPalette::Mid));
        p.drawRect(area);
        for (int t = 0; t <= 4; ++t) {
            const qreal x = area.right() - area.width() * t / 4;
            p.setPen(palette().color(QPalette::Midlight));
            p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
            p.setPen(text);
            p.drawText(QRectF(x - 26, area.bottom() + 1, 52, line), Qt::AlignCenter,
                       tr("%1 s").arg(-WindowMs / 1000 * t / 4));
        }
        for (int v : {0, top, spec.warning, spec.high}) {
            if (v == spec.warning || v == spec.high) {
                p.setPen(QPen(styleFor(spec.level(v)).color, 1, Qt::DashLine));
                p.drawLine(QPointF(area.left(), y(v)), QPointF(area.right(), y(v)));
                if ((spec.high - spec.warning) * area.height() / top < line) continue;
            }
            p.setPen(text);
            p.drawText(QRectF(0, y(v) - line / 2.0, 48, line),
                       Qt::AlignRight | Qt::AlignVCenter, QString::number(v));
        }

        if (history.points.empty()) {
            p.setPen(palette().color(QPalette::Text));
            p.drawText(area, Qt::AlignCenter, tr("最近 %1 秒暂无有效采样").arg(WindowMs / 1000));
        }
        QPointF previous;
        bool first = true;
        for (const auto &point : history.points) {
            const auto &s = point.sample;
            const QPointF pos(area.right() - (now - s.tick) * area.width() / WindowMs, y(s.values[i]));
            const auto color = styleFor(s.level(i)).color;
            p.setPen(QPen(color, 2));
            if (!first && !point.start) p.drawLine(previous, pos);
            p.setBrush(color);
            p.drawEllipse(pos, 1.6, 1.6);
            previous = pos;
            first = false;
        }
    }
}
