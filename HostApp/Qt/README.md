# Qt 上位机：DHT11 温湿度显示

用 Qt C++ 编写的 Windows 上位机，通过串口接收单片机上报的数据，实时显示温度/湿度数值与曲线。

## 功能

- 串口选择 / 波特率选择 / 打开关闭串口
- 实时数值显示：温度（°C）、湿度（%）
- 温度（左轴）与湿度（右轴）双曲线，最多保留 240 个采样点
- 状态栏显示连接状态与收到的原始数据

## 环境要求

- Qt 5.12 及以上（Qt 6 亦可）
- **Qt Serial Port 模块**（`QT += serialport`）
  - Windows 安装 Qt 时勾选 “Qt Serial Port” 组件
  - Linux 需安装 `libqt5serialport5-dev`（Qt5）或 `libqt6serialport6-dev`（Qt6）

## 编译运行

方式一（Qt Creator）：
1. 打开 `DHT11HostApp.pro`
2. 选择套件 → 构建 → 运行

方式二（命令行）：
```bash
qmake DHT11HostApp.pro
make          # Windows 下用 nmake 或 mingw32-make
```

## 使用

1. 用 USB-TTL 连接单片机（单片机 TX → USB-TTL RX，共地）。
2. 运行上位机，选择对应串口，波特率选 **115200**。
3. 点击 “打开串口”，即可看到每 2 秒刷新一次的温度/湿度与曲线。

## 协议

单片机按以下格式每 2 秒发送一条（`\r\n` 结尾）：

```
T:25.0C H:45.0%
```

上位机用正则 `T:(\d+\.?\d*)`、`H:(\d+\.?\d*)` 解析。
