QT       += core gui widgets serialport

CONFIG   += c++17
CONFIG   -= app_bundle

TARGET    = DHT11HostApp
TEMPLATE  = app

# Qt 5 / Qt 6 均可，需要安装 Qt Serial Port 模块
# Linux 下还需要: sudo apt install libqt5serialport5-dev

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    plotwidget.cpp

HEADERS += \
    mainwindow.h \
    plotwidget.h
