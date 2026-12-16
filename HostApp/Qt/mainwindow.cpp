#include "mainwindow.h"
#include "plotwidget.h"

#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSerialPortInfo>
#include <QStatusBar>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_serial(new QSerialPort(this))
{
    buildUi();
    refreshPortList();

    connect(m_serial, &QSerialPort::readyRead, this, &MainWindow::onReadData);
    connect(m_serial, &QSerialPort::errorOccurred, this, &MainWindow::onSerialError);
}

MainWindow::~MainWindow()
{
    if (m_serial->isOpen())
    {
        m_serial->close();
    }
}

void MainWindow::buildUi()
{
    setWindowTitle("DHT11 温湿度上位机");

    QWidget *central = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(central);

    /* 顶部：串口设置 */
    QHBoxLayout *topLayout = new QHBoxLayout;
    topLayout->addWidget(new QLabel("串口:"));

    m_portCombo = new QComboBox;
    m_portCombo->setMinimumWidth(160);
    topLayout->addWidget(m_portCombo);

    topLayout->addWidget(new QLabel("波特率:"));
    m_baudCombo = new QComboBox;
    m_baudCombo->addItems({"9600", "19200", "38400", "57600", "115200"});
    m_baudCombo->setCurrentText("115200");
    topLayout->addWidget(m_baudCombo);

    QPushButton *refreshBtn = new QPushButton("刷新");
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshPorts);
    topLayout->addWidget(refreshBtn);

    m_openButton = new QPushButton("打开串口");
    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::onOpenPort);
    topLayout->addWidget(m_openButton);

    topLayout->addStretch();
    mainLayout->addLayout(topLayout);

    /* 数值显示 */
    QHBoxLayout *valueLayout = new QHBoxLayout;

    QGroupBox *tempGroup = new QGroupBox("温度");
    QVBoxLayout *tempLayout = new QVBoxLayout(tempGroup);
    m_tempLabel = new QLabel("--.-");
    m_tempLabel->setAlignment(Qt::AlignCenter);
    m_tempLabel->setStyleSheet("font-size:48px; font-weight:bold; color:#e74c3c;");
    tempLayout->addWidget(m_tempLabel);
    QLabel *tempUnit = new QLabel("°C");
    tempUnit->setAlignment(Qt::AlignCenter);
    tempLayout->addWidget(tempUnit);
    valueLayout->addWidget(tempGroup);

    QGroupBox *humiGroup = new QGroupBox("湿度");
    QVBoxLayout *humiLayout = new QVBoxLayout(humiGroup);
    m_humiLabel = new QLabel("--.-");
    m_humiLabel->setAlignment(Qt::AlignCenter);
    m_humiLabel->setStyleSheet("font-size:48px; font-weight:bold; color:#2980b9;");
    humiLayout->addWidget(m_humiLabel);
    QLabel *humiUnit = new QLabel("%");
    humiUnit->setAlignment(Qt::AlignCenter);
    humiLayout->addWidget(humiUnit);
    valueLayout->addWidget(humiGroup);

    mainLayout->addLayout(valueLayout);

    /* 曲线 */
    m_plot = new PlotWidget;
    m_plot->setMinimumHeight(280);
    mainLayout->addWidget(m_plot, 1);

    setCentralWidget(central);
    resize(780, 540);

    m_statusLabel = new QLabel("未打开");
    statusBar()->addWidget(m_statusLabel);
}

void MainWindow::refreshPortList()
{
    QString prev;
    if (m_portCombo->currentIndex() >= 0)
    {
        prev = m_portCombo->currentData().toString();
    }

    m_portCombo->clear();
    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports)
    {
        QString text = info.portName();
        if (!info.description().isEmpty())
        {
            text += " (" + info.description() + ")";
        }
        m_portCombo->addItem(text, info.portName());
    }

    if (!prev.isEmpty())
    {
        int idx = m_portCombo->findData(prev);
        if (idx >= 0)
        {
            m_portCombo->setCurrentIndex(idx);
        }
    }
}

void MainWindow::onRefreshPorts()
{
    refreshPortList();
    m_statusLabel->setText(QString("检测到 %1 个串口").arg(m_portCombo->count()));
}

void MainWindow::onOpenPort()
{
    if (m_serial->isOpen())
    {
        m_serial->close();
        m_openButton->setText("打开串口");
        m_statusLabel->setText("已关闭");
        m_portCombo->setEnabled(true);
        m_baudCombo->setEnabled(true);
        return;
    }

    if (m_portCombo->currentIndex() < 0)
    {
        QMessageBox::warning(this, "提示", "未检测到可用串口，请检查连接后点击“刷新”。");
        return;
    }

    m_serial->setPortName(m_portCombo->currentData().toString());
    m_serial->setBaudRate(m_baudCombo->currentText().toInt());
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite))
    {
        QMessageBox::critical(this, "错误", "打开串口失败：" + m_serial->errorString());
        return;
    }

    m_openButton->setText("关闭串口");
    m_statusLabel->setText("已打开 " + m_serial->portName() + " @ " + m_baudCombo->currentText());
    m_portCombo->setEnabled(false);
    m_baudCombo->setEnabled(false);
    m_plot->clearData();
    m_buffer.clear();
}

void MainWindow::onReadData()
{
    m_buffer.append(m_serial->readAll());

    int idx;
    while ((idx = m_buffer.indexOf('\n')) >= 0)
    {
        QByteArray line = m_buffer.left(idx).trimmed();
        m_buffer.remove(0, idx + 1);
        if (!line.isEmpty())
        {
            parseLine(line);
        }
    }
}

void MainWindow::parseLine(const QByteArray &line)
{
    const QString text = QString::fromLocal8Bit(line);

    QRegularExpression reT("T:\\s*(-?\\d+(?:\\.\\d+)?)");
    QRegularExpression reH("H:\\s*(-?\\d+(?:\\.\\d+)?)");

    QRegularExpressionMatch mT = reT.match(text);
    QRegularExpressionMatch mH = reH.match(text);

    if (mT.hasMatch() && mH.hasMatch())
    {
        double temp = mT.captured(1).toDouble();
        double humi = mH.captured(1).toDouble();

        m_tempLabel->setText(QString::number(temp, 'f', 1));
        m_humiLabel->setText(QString::number(humi, 'f', 1));
        m_plot->addSample(temp, humi);
        m_statusLabel->setText(QString("温度 %1°C | 湿度 %2%")
                                   .arg(temp, 0, 'f', 1)
                                   .arg(humi, 0, 'f', 1));
    }
    else
    {
        m_statusLabel->setText("收到: " + text);
    }
}

void MainWindow::onSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::ResourceError)
    {
        m_serial->close();
        m_openButton->setText("打开串口");
        m_statusLabel->setText("串口连接丢失");
        m_portCombo->setEnabled(true);
        m_baudCombo->setEnabled(true);
    }
}
