#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QByteArray>
#include <QSerialPort>

class QLabel;
class QComboBox;
class QPushButton;
class PlotWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onOpenPort();
    void onReadData();
    void onRefreshPorts();
    void onSerialError(QSerialPort::SerialPortError error);

private:
    void buildUi();
    void refreshPortList();
    void parseLine(const QByteArray &line);

    QSerialPort *m_serial;
    QByteArray  m_buffer;

    QComboBox   *m_portCombo;
    QComboBox   *m_baudCombo;
    QPushButton *m_openButton;
    QLabel      *m_tempLabel;
    QLabel      *m_humiLabel;
    QLabel      *m_statusLabel;
    PlotWidget  *m_plot;
};

#endif // MAINWINDOW_H
