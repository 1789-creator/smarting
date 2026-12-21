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
| LCD（FSMC） | PD7=CS(NE1)、PD11=DC(A16)、PD4=NOE、PD5=NWE、PD14/PD15/PD0/PD1/PD8~PD10 + PE7~PE15=D0~D15、PE1=RST、PD12=BK | 野火指南者 3.2 寸屏，低电平背光；ILI9341 / ST7789V 自动识别 |
| 触摸屏（XPT2046） | CS=PD13、DCLK=PE0、DIN=PE2、DOUT=PE3、PENIRQ=PE4 | 3.2 寸电阻屏触摸脚（原理图 LCD_TP），触摸任意位置切换 LCD 页面 |

## 功能（FreeRTOS 任务划分）

| 任务 | 优先级 | 功能 |
|------|--------|------|
| vLedTask | 2 | K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色 |
| vBeepTask | 2 | K2 开关 SOS 蜂鸣器 |
| vDht11Task | 1 | 每 2 秒读一次 DHT11 并通过串口上报 |
| vDisplayTask | 1 | 先铺 240×320 壁纸，再用 GB2312 点阵字库叠加显示温湿度、时间日期、姓名/班级/学号（每 200ms 检查刷新） |
| vTouchTask | 1 | 每 20ms 检测 XPT2046 的 PENIRQ，连续 3 次（约 60ms）为低后切换一页，松开才能再次触发 |

按键 K1/K2 用 EXTI 外部中断 + 二值信号量，中断里 `xSemaphoreGiveFromISR` 通知任务。

> **K1 页面切换**：LCD 有两个页面，每按一次 K1 在「DHT11 温湿度 + 时间日期」和「姓名 / 班级 / 学号」之间切换（K1 原来的七色灯开关功能保留，同一次按键同时生效）。
> **触摸页面切换**：也可直接用手触摸屏幕任意位置，触摸一次同样在两页之间切换（与 K1 并行可用）。
> 第二屏（个人信息页）文字固定为洋红色（`app.c` 中的 `INFO_PAGE_COLOR` 可改），与第一屏配色区分。
> 个人信息在 `User/app/app.c` 顶部的 `DISPLAY_NAME` / `DISPLAY_CLASS` / `DISPLAY_ID` 三个宏里修改。
> 已内置 GB2312 16×16 中文点阵字库（7445 个字符）和 ASCII 16×16 点阵字库，页面上直接显示中文。字符串支持 UTF-8 和 GB2312 两种编码，在 Keil 里直接改 `DISPLAY_NAME` / `DISPLAY_CLASS` / `DISPLAY_ID` 为中文即可。

## 目录结构

```
├── Libraries\       CMSIS + STM32F10x 标准外设库
├── FreeRTOS\        FreeRTOS 内核（tasks/queue/list/port/heap_4 + 配置）
├── STemWin图形库\   其中的 Config\lcd\bsp_ili9341_lcd.c 为本次使用的 ILI9341/ST7789V(FSMC) 驱动；STemWin 库本身已不参与编译
├── User\
│   ├── main.c       初始化 + vTaskStartScheduler
│   ├── app\         应用任务（LED / 蜂鸣器 / DHT11 / LCD 显示）
│   └── bsp\         驱动（dht11 / key / led / beep / usart / rtc）
│       ├── bsp_lcd_text.c/.h   点阵文字绘制（UTF-8 / GB2312 字符串）
│       ├── font_gb2312_16x16.c/.h  GB2312 全字库 7445 字，16×16
│       ├── font_ascii_16x16.c/.h   ASCII 16×16 点阵
│       ├── bsp_wallpaper.c/.h      240×320 壁纸绘制
│       ├── wallpaper_data.c/.h     两页壁纸：256 色调色板 + 索引位图
│       └── bsp_touch.c/.h          XPT2046 触摸检测
├── MDK-ARM\
│   └── DHT11.uvprojx Keil 工程
├── Tools\
│   ├── gen_font.py     点阵字库生成脚本
│   └── gen_wallpaper.py 壁纸/布局背景生成脚本
└── keilkill.bat     清理编译产物的脚本
```

## 编译

1. 用 Keil µVision5 打开 `MDK-ARM\DHT11.uvprojx`；
2. 按 F7 编译，生成 `Output\DHT14.hex`（工程 OutputName 已改为 DHT14）；
3. 用 J-Link 下载（F8）或 FlyMcu 串口 ISP 烧录。

## 说明

- FreeRTOS 使用 SysTick 作为系统节拍（`configTICK_RATE_HZ = 1000`），中断优先级分组为 `NVIC_PriorityGroup_4`；
- DHT11 的微秒/毫秒延时用 TIM2 实现，不依赖 SysTick，与 FreeRTOS 互不冲突；
- 按键 EXTI 中断优先级设为 6（≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY` 的 5），符合 FreeRTOS 从 ISR 调用 API 的要求；
- LCD 通过 FSMC Bank1 NORSRAM1（命令地址 0x60000000、数据地址 0x60020000）以 16 位总线驱动，自动识别 ILI9341 / ST7789V 并加载对应初始化序列；显示由点阵字库直接绘制，不再依赖 emWin；
- GB2312 16 点阵字库（约 253KB）和两页 240×320 的 256 色壁纸（各约 77KB）都放在内部 Flash 只读数据中：RO 数据约 418KB，总 Flash 占用约 442KB < 512KB；
- 壁纸（用户提供的两张 Q 版人物图）、暗色渐变、圆角标题条/卡片、装饰线均已烘焙进 `wallpaper_data.c` 的 8 位索引图；`Tools/gen_wallpaper.py` 可重新生成；
- 上电后显示两页壁纸界面，并向 USART1 打印 `LCD ID: 0x9341` 或 `0x8552`，便于确认屏幕控制器；
- 时间来自 STM32F103 内部 RTC（LSE 32.768kHz，起振失败时回退 LSI），首次上电从 2026-01-01 00:00:00 开始计数，由 `bsp_rtc.c` 换算为日期时间；

> 原理图主控为 STM32F103VET6（野火指南者，512KB Flash / 64KB RAM）；工程器件仍选 STM32F103ZE（同高密度、同 Flash/RAM，代码兼容）。
