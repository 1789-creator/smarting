# smarting —— STM32F103 FreeRTOS：DHT11 温湿度 + LCD 显示 + K1/K2 按键控制七色灯/蜂鸣器

基于 **FreeRTOS V9.0.0** 的 STM32F103 工程：DHT11 温湿度采集并通过 USART1 串口上报，同时在 LCD 上实时显示温湿度、时间与日期；外接 MPU6050 六轴模块晃动计步（**晃一下单片机记一步**），第一屏底部显示当日步数（无需按键或手动清零，过零点自动重新统计；未检测到传感器时显示 `--`）；K1/K2 两个按键分别控制七色 RGB 灯和 SOS 蜂鸣器。

## 硬件接线

| 器件 | 引脚 | 说明 |
|------|------|------|
| DHT11 DATA | PE6 | 单总线数据线（开漏驱动 + 上拉输入，模块需有上拉电阻） |
| DHT11 VCC  | 3.3V | 供电 |
| DHT11 GND  | GND | 地 |
| RGB 红/绿/蓝 | PB5 / PB0 / PB1 | 共阳七色灯，低电平点亮 |
| 蜂鸣器     | PA8 | 高电平响 |
| 按键 K1    | PA0 | 高电平按下（外部下拉） |
| 按键 K2    | PC13 | 高电平按下 |
| USART1 TX/RX | PA9 / PA10 | 115200 8N1 |
| MPU6050（外接） | 首选 SCL=PB6、SDA=PB7；备选 SCL=PB12、SDA=PB13；VCC=3.3V、GND=GND | 软件 I2C；固件依次自动尝试两组引脚，并自动交换组内 SCL/SDA。PB6/PB7 与板载 AT24C02 共用 4.7k 上拉；**PB12/PB13 没有板载上拉，需模块自带或外加 4.7k~10k 上拉到 3.3V**；AD0=0 地址 0x68（自动兼容 0x69） |
| LCD（FSMC） | PD7=CS(NE1)、PD11=DC(A16)、PD4=NOE、PD5=NWE、PD14/PD15/PD0/PD1/PD8~PD10 + PE7~PE15=D0~D15、PE1=RST、PD12=BK | 野火指南者 3.2 寸屏，低电平背光；ILI9341 / ST7789V 自动识别 |
| 触摸屏（XPT2046） | CS=PD13、DCLK=PE0、DIN=PE2、DOUT=PE3、PENIRQ=PE4 | 3.2 寸电阻屏触摸脚（原理图 LCD_TP），触摸任意位置切换 LCD 页面 |

## 功能（FreeRTOS 任务划分）

| 任务 | 优先级 | 功能 |
|------|--------|------|
| vLedTask | 2 | K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色 |
| vBeepTask | 2 | K2 开关 SOS 蜂鸣器 |
| vDht11Task | 1 | 每 2 秒读一次 DHT11；每次最多重试 3 次（间隔 100ms），失败时串口打印 PE6 实时电平，便于检查接线 |
| vTimeSyncTask | 1 | 解析 USART1 收到的 `TIME=YYYY-MM-DD HH:MM:SS` 校时命令并更新 RTC（每 20ms 检查一次环形缓冲区） |
| vStepTask | 2 | 每 20ms（50Hz）读一次 MPU6050 三轴加速度，检测一次晃动记一步，之后须连续静止 600ms 才允许下一次；每秒检查 RTC 日期，跨天自动清零，步数变化写入备份寄存器 |
| vDisplayTask | 1 | 先铺 240×320 壁纸，再用必要字符点阵字库叠加显示温湿度、时间日期、实时步数、姓名/班级/学号（每 200ms 检查刷新） |
| vTouchTask | 1 | 每 20ms 检测 XPT2046 的 PENIRQ，连续 3 次（约 60ms）为低后切换一页，松开才能再次触发 |

按键 K1/K2 用 EXTI 外部中断 + 二值信号量，中断里 `xSemaphoreGiveFromISR` 通知任务。

> **K1 页面切换**：LCD 有两个页面，每按一次 K1 在「DHT11 温湿度 + 时间日期 + 步数」和「姓名 / 班级 / 学号」之间切换（K1 原来的七色灯开关功能保留，同一次按键同时生效）。
> **触摸页面切换**：也可直接用手触摸屏幕任意位置，触摸一次同样在两页之间切换（与 K1 并行可用）。
> 第二屏（个人信息页）文字固定为洋红色（`app.c` 中的 `INFO_PAGE_COLOR` 可改），与第一屏配色区分。
> 个人信息在 `User/app/app.c` 顶部的 `DISPLAY_NAME` / `DISPLAY_CLASS` / `DISPLAY_ID` 三个宏里修改。
> 字库只保留固件实际显示的字符：**19 个 ASCII 字符 + 28 个非 ASCII 字符**（常用汉字、全角冒号、℃）。字符串仍支持 UTF-8 和 GB2312 两种编码；如果要改姓名/班级或新增界面文字，请先把新字符加入 `Tools/gen_font.py` 的 `UI_TEXT`，重新运行脚本生成字库后再编译，否则字库里没有的字会显示成 `?`。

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
│       ├── font_gb2312_16x16.c/.h  GB2312 必要汉字子集（28 字），16×16
│       ├── font_ascii_16x16.c/.h   必要 ASCII 子集（19 字符），16×16
│       ├── bsp_wallpaper.c/.h      240×320 壁纸绘制
│       ├── wallpaper_data.c/.h     两页壁纸：256 色调色板 + 索引位图
│       ├── bsp_touch.c/.h          XPT2046 触摸检测
│       ├── bsp_mpu6050.c/.h        MPU6050 加速度计驱动（软件 I2C，PB6=SCL / PB7=SDA）
│       └── bsp_pedometer.c/.h      计步算法、阈值与备份寄存器保存
├── MDK-ARM\
│   └── DHT11.uvprojx Keil 工程
├── Tools\
│   ├── gen_font.py     按 UI_TEXT 生成最小点阵字库（只保留用到的字）
│   ├── gen_wallpaper.py 壁纸/布局背景生成脚本
│   ├── sync_pc_time.ps1 电脑本地时间 → 串口校时脚本（自动找 CH340 串口）
│   └── sync_pc_time.cmd 双击运行上面的校时脚本
└── keilkill.bat     清理编译产物的脚本
```

## 编译

1. 用 Keil µVision5 打开 `MDK-ARM\DHT11.uvprojx`；
2. 按 F7 编译，生成 `Output\<OutputName>.hex`（以 Keil 工程里 Target → Output → Name of Executable 的当前设置为准）；
3. 用 J-Link 下载（F8）或 FlyMcu 串口 ISP 烧录。

## 时间同步（与电脑本地时间一致）

1. 编译时，`bsp_rtc.c` 用 `__DATE__` / `__TIME__` 记录 Keil 所在电脑的本地时间；新固件首次上电会把 RTC 初始化为这个时间。
2. 板子通过 USB 线（CH340，USART1，115200 8N1）连到电脑后，在工程目录运行一次：

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\Tools\sync_pc_time.ps1
   ```

   也可以直接双击 `Tools\sync_pc_time.cmd`。脚本会自动找到 CH340 串口，把电脑当前本地时间用下面的命令发给单片机，并每 20 秒重新校准一次（按 Ctrl+C 退出）：

   ```
   TIME=2026-12-21 09:30:00\n
   ```

3. 固件收到合法时间后回 `TIME OK: YYYY-MM-DD HH:MM:SS\r\n`，随后第一屏时间/日期立即刷新；也可发送 `TIME?` 查询 RTC 当前时间。RTC 本身会继续走时，电脑脚本退出后不会停表。
4. 如果串口不是 CH340 或自动识别失败，可手动指定端口：`...\sync_pc_time.ps1 -Port COM3`；只同步一次可加 `-Once`。

## 计步（外接 MPU6050，晃动计步）

1. 按上表接线：MPU6050 首选 **SCL→PB6、SDA→PB7、VCC→3.3V、GND→GND**；如果仍无应答，可改接备选 **SCL→PB12、SDA→PB13**（JP3 排针的 B12/B13）。注意 PB12/PB13 没有板载上拉，模块必须自带 SCL/SDA 上拉电阻，否则要外接 4.7k~10k 到 3.3V。AD0 悬空/接地为 0x68，接高电平为 0x69；驱动会依次尝试 PB6/PB7、PB12/PB13，并自动交换每组内 SCL/SDA。
2. 上电后 `vStepTask` 初始化 MPU6050（±4g、DLPF 约 44Hz、内部 100Hz），只有读到有效 WHO_AM_I（非 `0x00`/`0xFF`）才打印 `MPU6050 OK: ID=0x68, steps=N`；未找到模块时打印 `MPU6050 no ACK (PB6=.. PB7=.. PB12=.. PB13=..)`（显示两组的实际电平），并继续打印 `I2C scan: ...` 列出总线上有应答的 7 位地址（板载 EEPROM 是 `50`；扫到 `50` 说明 PB6/PB7 的软件 I2C 正常）；能应答但配置失败时打印 `MPU6050 config failed (ID=0x..)`；屏幕步数显示 `--`，并每 1 秒重试。软件 I2C 约 60kHz，兼容 SCL/SDA 接反。
3. 计步算法在 `bsp_pedometer.c`：每 20ms 分别用一阶低通估计三轴重力分量 `gx/gy/gz`，再求线性加速度向量幅值 `sqrt((ax-gx)²+(ay-gy)²+(az-gz)²)`，无论上下、左右还是前后方向晃动都能检测 → 幅值超过 `PEDOMETER_SHAKE_RAW`（约 0.122g）记一步并立即锁定；之后幅值必须连续 600ms 保持在 `PEDOMETER_REST_RAW`（约 0.049g）以内才解锁下一次。**晃一下只记一步**，一次晃动中的多个加速度峰不会重复计数。阈值可按手感调整。
4. 上电后自动开始统计，不需要按任何键，也不需要用串口发送 START 命令。稳定静止约 0.6 秒后即可晃一下计数；每晃一次、停稳后再晃下一次，每次加 1。算法每秒检查一次 RTC 日期：到 00:00 自动把步数从 0 重新统计，当天内复位/重新上电会从备份寄存器继续累计；首次烧录本版本时旧步数记录会一次性重置。
5. 步数保存在备份寄存器 BKP_DR4/DR5，DR7 保存统计日期，DR6 保存有效标记。`STEPS?` / `STEPS=0` 和 `Tools\sync_pc_time.cmd -ResetSteps` 仍保留，作为可选的手动查询/清零功能，不影响自动统计。
6. 实机测试建议：上电等约 0.6 秒，单次晃动单片机后停稳约 0.6 秒，屏幕步数应加 1；连续晃动或一次晃动幅度很大都只记 1 步，停稳后下一次晃动再继续加。若晃一下不触发可适当调低 `PEDOMETER_SHAKE_RAW`，若太灵敏/误触发可调高。

## 说明

- FreeRTOS 使用 SysTick 作为系统节拍（`configTICK_RATE_HZ = 1000`），中断优先级分组为 `NVIC_PriorityGroup_4`；
- DHT11 的微秒/毫秒延时用 TIM2 实现，不依赖 SysTick，与 FreeRTOS 互不冲突；起始信号改用开漏输出并在释放为输入上拉后才计时等待，避免传感器提前拉低时产生总线争用；失败后自动重试 3 次，串口提示 `DHT11 no response (PE6=1)`（未接/未拉低）或 `PE6=0`（线路被拉低）；
- 按键 EXTI 中断优先级设为 6（≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY` 的 5），符合 FreeRTOS 从 ISR 调用 API 的要求；
- LCD 通过 FSMC Bank1 NORSRAM1（命令地址 0x60000000、数据地址 0x60020000）以 16 位总线驱动，自动识别 ILI9341 / ST7789V 并加载对应初始化序列；显示由点阵字库直接绘制，不再依赖 emWin；
- 字库已精简为必要字符子集（19 个 ASCII + 28 个中文/符号字形），不再内置完整 7445 字 GB2312 表；两页 240×320 的 256 色壁纸（各约 77KB）仍在内部 Flash 中。当前 RO 数据约 153KB，Code+RO 约 172KB（小于 512KB Flash），生成的 HEX 文件约 494KB；
- 壁纸（用户提供的两张 Q 版人物图）、暗色渐变、圆角标题条/卡片、装饰线均已烘焙进 `wallpaper_data.c` 的 8 位索引图；`Tools/gen_wallpaper.py` 可重新生成；
- 上电后显示两页壁纸界面，并向 USART1 打印 `LCD ID: 0x9341` 或 `0x8552`，便于确认屏幕控制器；
- 时间来自 STM32F103 内部 RTC（LSE 32.768kHz，起振失败时回退 LSI）；`BSP_RTC_Init` 优先用编译时间初始化，之后由 `Tools/sync_pc_time.ps1` 通过 USART1 与电脑本地时间对齐；
- USART1 接收使用 RXNE 中断 + 128 字节环形缓冲区，发送整帧时关中断避免与 DHT11 上报交叉；步数由 `bsp_pedometer.c` 计算并在第一屏底部卡片第三行实时刷新；
- MPU6050 使用 PB6/PB7 软件 I2C（开漏输出），不占用硬件 I2C 外设，也不影响板载 AT24C02 EEPROM；每次计步及跨天清零后写 BKP_DR4/DR5/DR7 持久化；

> 原理图主控为 STM32F103VET6（野火指南者，512KB Flash / 64KB RAM）；工程器件仍选 STM32F103ZE（同高密度、同 Flash/RAM，代码兼容）。
