# smarting —— STM32F103 FreeRTOS：DHT11 温湿度 + LCD 显示 + K1/K2 按键控制七色灯/蜂鸣器

基于 **FreeRTOS V9.0.0** 的 STM32F103 工程：DHT11 温湿度采集并通过 USART1 串口上报，同时在 LCD 上实时显示温湿度、时间与日期；K1/K2 两个按键分别控制七色 RGB 灯和 SOS 蜂鸣器。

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
| LCD（FSMC） | PD7=CS(NE1)、PD11=DC(A16)、PD4=NOE、PD5=NWE、PD14/PD15/PD0/PD1/PD8~PD10 + PE7~PE15=D0~D15、PE1=RST、PD12=BK | 野火 3.2 寸 ILI9341 屏，低电平背光 |

## 功能（FreeRTOS 任务划分）

| 任务 | 优先级 | 功能 |
|------|--------|------|
| vLedTask | 2 | K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色 |
| vBeepTask | 2 | K2 开关 SOS 蜂鸣器 |
| vDht11Task | 1 | 每 2 秒读一次 DHT11 并通过串口上报 |
| vDisplayTask | 1 | 用 STemWin 在 LCD 上显示温湿度、时间和日期（每 200ms 刷新） |

按键 K1/K2 用 EXTI 外部中断 + 二值信号量，中断里 `xSemaphoreGiveFromISR` 通知任务。

> **K1 页面切换**：LCD 有两个页面，每按一次 K1 在「DHT11 温湿度 + 时间日期」和「姓名 / 班级 / 学号」之间切换（K1 原来的七色灯开关功能保留，同一次按键同时生效）。
> 每次切换到第二屏（个人信息页）时，第二屏的字体颜色会在红 / 绿 / 蓝 / 黄 / 紫 / 青 / 橙 / 白之间自动换一种。
> 个人信息在 `User/app/app.c` 顶部的 `DISPLAY_NAME` / `DISPLAY_CLASS` / `DISPLAY_ID` 三个宏里修改。
> 注意：emWin 自带字体只含 ASCII，姓名/班级请先用拼音或英文；如需中文显示要另外添加中文字库。

## 目录结构

```
├── Libraries\       CMSIS + STM32F10x 标准外设库
├── FreeRTOS\        FreeRTOS 内核（tasks/queue/list/port/heap_4 + 配置）
├── STemWin图形库\   STemWin 图形库 + emWin 配置 + ILI9341(FSMC) 驱动
├── User\
│   ├── main.c       初始化 + vTaskStartScheduler
│   ├── app\         应用任务（LED / 蜂鸣器 / DHT11 / LCD 显示）
│   └── bsp\         驱动（dht11 / key / led / beep / usart / rtc）
├── MDK-ARM\
│   └── DHT11.uvprojx Keil 工程
└── keilkill.bat     清理编译产物的脚本
```

## 编译

1. 用 Keil µVision5 打开 `MDK-ARM\DHT11.uvprojx`；
2. 按 F7 编译，生成 `Output\DHT11.hex`；
3. 用 J-Link 下载（F8）或 FlyMcu 串口 ISP 烧录。

## 说明

- FreeRTOS 使用 SysTick 作为系统节拍（`configTICK_RATE_HZ = 1000`），中断优先级分组为 `NVIC_PriorityGroup_4`；
- DHT11 的微秒/毫秒延时用 TIM2 实现，不依赖 SysTick，与 FreeRTOS 互不冲突；
- 按键 EXTI 中断优先级设为 6（≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY` 的 5），符合 FreeRTOS 从 ISR 调用 API 的要求；
- LCD 通过 FSMC Bank1 NORSRAM1（命令地址 0x60000000、数据地址 0x60020000）以 16 位总线驱动 ILI9341，emWin 使用 32KB 内部 SRAM 缓冲（`GUIConf.c`）；
- 时间来自 STM32F103 内部 RTC（LSE 32.768kHz，起振失败时回退 LSI），首次上电从 2026-01-01 00:00:00 开始计数，由 `bsp_rtc.c` 换算为日期时间；
- emWin 与 FreeRTOS 通过 `GUI_X_FreeRTOS.c` 适配（工程已定义 `OS_SUPPORT`，`GUI_OS=1`）。

> 目标芯片 STM32F103ZE（野火 iSO-STM32 板，512KB Flash）。若用 C8T6 需改器件/启动文件/宏/Flash 大小。
