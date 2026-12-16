#ifndef PLOTWIDGET_H
#define PLOTWIDGET_H

#include <QWidget>
#include <QVector>

/* 简单的温湿度曲线控件：左轴温度，右轴湿度 */
class PlotWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PlotWidget(QWidget *parent = nullptr);

    void addSample(double temperature, double humidity);
    void clearData();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_temperature;
    QVector<double> m_humidity;
    int m_maxPoints;
};

#endif // PLOTWIDGET_H
