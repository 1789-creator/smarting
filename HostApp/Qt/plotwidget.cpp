#include "plotwidget.h"

#include <QPainter>

PlotWidget::PlotWidget(QWidget *parent)
    : QWidget(parent)
    , m_maxPoints(240)
{
    setMinimumHeight(280);
}

void PlotWidget::addSample(double temperature, double humidity)
{
    m_temperature.append(temperature);
    m_humidity.append(humidity);

    while (m_temperature.size() > m_maxPoints)
    {
        m_temperature.removeFirst();
    }
    while (m_humidity.size() > m_maxPoints)
    {
        m_humidity.removeFirst();
    }
    update();
}

void PlotWidget::clearData()
{
    m_temperature.clear();
    m_humidity.clear();
    update();
}

void PlotWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const int marginL = 64, marginR = 56, marginT = 24, marginB = 28;
    const double plotLeft = marginL;
    const double plotTop = marginT;
    const double plotW = width() - marginL - marginR;
    const double plotH = height() - marginT - marginB;
    const double plotRight = plotLeft + plotW;
    const double plotBottom = plotTop + plotH;

    p.fillRect(rect(), Qt::white);

    /* 固定量程：温度 -10~60°C，湿度 0~100% */
    const double tMin = -10.0, tMax = 60.0;
    const double hMin = 0.0, hMax = 100.0;

    p.setFont(QFont("Microsoft YaHei", 8));

    /* 网格与刻度 */
    for (int i = 0; i <= 5; i++)
    {
        double y = plotTop + plotH * i / 5.0;
        p.setPen(QPen(QColor(0xe0, 0xe0, 0xe0)));
        p.drawLine(QPointF(plotLeft, y), QPointF(plotRight, y));

        double t = tMax - (tMax - tMin) * i / 5.0;
        double h = hMax - (hMax - hMin) * i / 5.0;

        p.setPen(QColor(0x40, 0x40, 0x40));
        p.drawText(QRectF(4, y - 9, marginL - 8, 18),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(t, 'f', 0) + "°C");
        p.drawText(QRectF(plotRight + 4, y - 9, marginR - 8, 18),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QString::number(h, 'f', 0) + "%");
    }

    auto toY = [&](double v, double mn, double mx) {
        return plotBottom - (v - mn) / (mx - mn) * plotH;
    };

    int n = m_temperature.size();
    if (n > 0)
    {
        double xStep = plotW / (double)(m_maxPoints - 1);

        if (n == 1)
        {
            p.setPen(QPen(QColor(0xe7, 0x4c, 0x3c), 3));
            p.drawPoint(QPointF(plotRight, toY(m_temperature[0], tMin, tMax)));
            p.setPen(QPen(QColor(0x29, 0x80, 0xb9), 3));
            p.drawPoint(QPointF(plotRight, toY(m_humidity[0], hMin, hMax)));
        }
        else
        {
            /* 温度曲线（红） */
            p.setPen(QPen(QColor(0xe7, 0x4c, 0x3c), 2));
            for (int i = 1; i < n; i++)
            {
                double x1 = plotRight - (n - i) * xStep;
                double x0 = plotRight - (n - (i - 1)) * xStep;
                p.drawLine(QPointF(x0, toY(m_temperature[i - 1], tMin, tMax)),
                           QPointF(x1, toY(m_temperature[i], tMin, tMax)));
            }

            /* 湿度曲线（蓝） */
            p.setPen(QPen(QColor(0x29, 0x80, 0xb9), 2));
            for (int i = 1; i < n; i++)
            {
                double x1 = plotRight - (n - i) * xStep;
                double x0 = plotRight - (n - (i - 1)) * xStep;
                p.drawLine(QPointF(x0, toY(m_humidity[i - 1], hMin, hMax)),
                           QPointF(x1, toY(m_humidity[i], hMin, hMax)));
            }
        }
    }

    /* 图例 */
    int lx = (int)plotLeft;
    int ly = 6;
    p.setPen(QPen(QColor(0xe7, 0x4c, 0x3c), 2));
    p.drawLine(lx, ly + 5, lx + 22, ly + 5);
    p.setPen(QColor(0x40, 0x40, 0x40));
    p.drawText(lx + 28, ly + 9, "温度(左轴 °C)");

    lx += 140;
    p.setPen(QPen(QColor(0x29, 0x80, 0xb9), 2));
    p.drawLine(lx, ly + 5, lx + 22, ly + 5);
    p.setPen(QColor(0x40, 0x40, 0x40));
    p.drawText(lx + 28, ly + 9, "湿度(右轴 %)");
}
