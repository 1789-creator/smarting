# smarting —— STM32F103 DHT11 温湿度 + K1/K2 按键控制七色灯/蜂鸣器

DHT11 温湿度传感器读取并通过 USART1 串口上报上位机；K1/K2 两个按键分别控制七色 RGB 灯和 SOS 蜂鸣器。附带 Qt 上位机（串口 + 曲线显示）。

## 硬件接线

| 器件 | 引脚 | 说明 |
|------|------|------|
| DHT11 DATA | PE6 | 单总线数据线（模块已带上拉电阻） |
| DHT11 VCC  | 3.3V | 供电 |
| DHT11 GND  | GND | 地 |
| RGB 红/绿/蓝 | PB5 / PB0 / PB1 | 共阳七色灯，低电平点亮 |
| 蜂鸣器     | PA8 | 高电平响 |
| 按键 K1    | PA0 | 高电平按下（外部下拉） |
| 按键 K2    | PC13 | 高电平按下 |
| USART1 TX/RX | PA9 / PA10 | 115200 8N1 |

## 功能

- **DHT11**：每 2 秒自动上报一次，格式 `T:25.0C H:45.0%`
- **K1（PA0）**：开/关七色灯，灯亮时每 500ms 切换一种颜色
- **K2（PC13）**：开/关 SOS 蜂鸣器
- **上位机**：Qt C++（QSerialPort + 自绘曲线）

## 目录结构

```
├── Libraries\       CMSIS + STM32F10x 标准外设库
├── User\
│   ├── main.c       程序入口
│   ├── app\         应用层（DHT11 上报 + K1/K2 任务）
│   └── bsp\         驱动（dht11 / key / led / beep / usart / time）
├── MDK-ARM\
│   └── DHT11.uvprojx Keil 工程（双击打开）
├── HostApp\Qt\      Qt 上位机
└── keilkill.bat     清理编译产物的脚本
```

## 编译

1. 用 Keil µVision5 打开 `MDK-ARM\DHT11.uvprojx`；
2. 按 F7 编译，生成 `Output\DHT11.hex`；
3. 用 J-Link 下载（F8）或 FlyMcu 串口 ISP 烧录。

> 目标芯片 STM32F103ZE（野火 iSO-STM32 板，512KB Flash）。若用 C8T6 需改器件/启动文件/宏/Flash 大小。
