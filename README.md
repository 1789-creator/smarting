# smarting —— STM32F103 FreeRTOS：DHT11 温湿度 + 晃动计步 + MQTT + LCD 显示 + K1/K2 七色灯/蜂鸣器

基于 **FreeRTOS V9.0.0** 的 STM32F103 工程：DHT11 温湿度采集并通过 USART1 串口上报，同时在 LCD 上实时显示温湿度、时间与日期；外接 MPU6050 六轴模块晃动计步（**晃一下单片机记一步**），第一屏底部显示当日步数（无需按键或手动清零，过零点自动重新统计；未检测到传感器时显示 `--`）；K1/K2 两个按键分别控制七色 RGB 灯和 SOS 蜂鸣器；还可通过板载 ESP8266 连接 WiFi，用 **MQTT 3.1.1** 定时上报温湿度/步数/时间，并接收远程命令。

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
| 板载 ESP8266（MQTT） | USART3_TX=PB10→W_RX、USART3_RX=PB11←W_TX；WIFI_EN=PB8、WIFI_RST=PB9；W_3V3=3.3V、GND=GND | 需按底板右侧丝印把 PB10/PB11/3V3/GND 与 ESP8266 的 W_RX/W_TX/W_3V3/GND 用跳线连好；USART3 115200 8N1，TCP 透明传输 |

## 功能（FreeRTOS 任务划分）

| 任务 | 优先级 | 功能 |
|------|--------|------|
| vLedTask | 2 | K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色 |
| vBeepTask | 2 | K2 开关 SOS 蜂鸣器 |
| vDht11Task | 1 | 每 2 秒读一次 DHT11；每次最多重试 3 次（间隔 100ms），失败时串口打印 PE6 实时电平，便于检查接线 |
| vTimeSyncTask | 1 | 解析 USART1 收到的 `TIME=YYYY-MM-DD HH:MM:SS` 校时命令并更新 RTC（每 20ms 检查一次环形缓冲区） |
| vStepTask | 2 | 每 20ms（50Hz）读一次 MPU6050 三轴加速度，检测一次晃动记一步；250ms 内不重复计步，短暂静止 180ms 或超时 1.2s 后允许下一次；每秒检查 RTC 日期，跨天自动清零，步数变化写入备份寄存器 |
| vDisplayTask | 1 | 先铺 240×320 壁纸，再用必要字符点阵字库叠加显示温湿度、时间日期、实时步数、姓名/班级/学号（每 200ms 检查刷新） |
| vTouchTask | 1 | 每 20ms 检测 XPT2046 的 PENIRQ，连续 3 次（约 60ms）为低后切换一页，松开才能再次触发 |
| vMqttTask | 1 | WiFi 留空时只打印提示并退出；配置后连接 WiFi/MQTT，每 5 秒发布 telemetry JSON，订阅 cmd 远程命令，维护 KeepAlive/PING、Last Will 和断线重连 |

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
│   │   ├── app_mqtt.c/.h     MQTT 任务（联网、上报 JSON、命令分发）
│   │   └── mqtt_config.h     WiFi SSID/密码、Broker、主题前缀、上报周期配置
│   └── bsp\         驱动（dht11 / key / led / beep / usart / rtc）
│       ├── bsp_lcd_text.c/.h   点阵文字绘制（UTF-8 / GB2312 字符串）
│       ├── font_gb2312_16x16.c/.h  GB2312 必要汉字子集（28 字），16×16
│       ├── font_ascii_16x16.c/.h   必要 ASCII 子集（19 字符），16×16
│       ├── bsp_wallpaper.c/.h      240×320 壁纸绘制
│       ├── wallpaper_data.c/.h     两页壁纸：256 色调色板 + 索引位图
│       ├── bsp_touch.c/.h          XPT2046 触摸检测
│       ├── bsp_mpu6050.c/.h        MPU6050 加速度计驱动（软件 I2C，PB6=SCL / PB7=SDA）
│       ├── bsp_pedometer.c/.h      计步算法、阈值与备份寄存器保存
│       ├── bsp_esp8266.c/.h        ESP8266 AT 驱动（USART3 WiFi + TCP 透明传输）
│       └── bsp_mqtt.c/.h           MQTT 3.1.1 报文编解码（CONNECT/PUBLISH/SUBSCRIBE/PING）
├── MDK-ARM\
│   └── DHT11.uvprojx Keil 工程
├── Tools\
│   ├── gen_font.py     按 UI_TEXT 生成最小点阵字库（只保留用到的字）
│   ├── gen_wallpaper.py 壁纸/布局背景生成脚本
│   ├── sync_pc_time.ps1 电脑本地时间 → 串口校时脚本（自动找 CH340 串口）
│   ├── sync_pc_time.cmd 双击运行上面的校时脚本
│   ├── mqtt_dashboard.html 浏览器 MQTT 仪表盘（mqtt.js，WebSocket 连接 Broker）
│   ├── mqtt_serial_bridge.py PC 串口 → MQTT 网关（ESP8266 未接时的备用方案）
│   └── requirements-mqtt.txt 串口桥接脚本的 Python 依赖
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

## MQTT（ESP8266 WiFi）

### 1. 配置

打开 `User/app/mqtt_config.h`，至少填写 WiFi 名称和密码：

```c
#define MQTT_WIFI_SSID          "你的2.4GHz WiFi名称"
#define MQTT_WIFI_PASSWORD      "WiFi密码"
#define MQTT_BROKER_HOST        "broker.emqx.io"    /* 可换成自己的 Broker */
#define MQTT_BROKER_PORT        1883U
#define MQTT_USE_TLS            0U                   /* TLS 服务器改为 1，端口通常 8883 */
#define MQTT_TOPIC_PREFIX       "smarting/249051191072"
#define MQTT_PUBLISH_PERIOD_MS  5000UL
```

- `MQTT_WIFI_SSID` 留空时固件只打印 `MQTT disabled: set WiFi SSID/password...`，不会启动联网，原有测温湿度/计步/校时功能不受影响。
- 仓库里的模板默认是公网测试服务器 `broker.emqx.io:1883`；接入自己的 EMQX Cloud Serverless 时填实例地址、TLS 8883 和认证信息。WiFi 密码和 MQTT 密码只保存在本地，不要提交到公共仓库。
- EMQX Cloud Serverless 只提供 TLS 8883 / WSS 8084，需要 `MQTT_USE_TLS=1`。部分老版本 ESP8266 AT 固件不支持 SSL 透明传输；如果串口打印 `MQTT: TCP connect failed`，请更新 ESP8266 AT 固件，或者改用 PC 串口桥接（支持 TLS）。
- 固件使用 MQTT 3.1.1、QoS 0、Clean Session、KeepAlive 60 秒；连接时带 Last Will（`<prefix>/status` = `offline`，retained），连接成功发布 `online`（retained）。
- 编译烧录后串口（USART1）会打印 `MQTT: connecting WiFi...`、`MQTT: connected` 等进度。

### 2. 主题与 JSON

| 主题 | 方向 | 内容 |
|------|------|------|
| `<prefix>/telemetry` | 固件 → 云端，每 5 秒 | `{"device":"smarting_249051191072","temp_c":29.8,"humi_pct":22.0,"steps":12,"step_ok":true,"page":0,"time":"2026-12-22 09:00:00"}` |
| `<prefix>/status` | 固件 → 云端，retained | `online` / `offline`（含掉线遗嘱） |
| `<prefix>/cmd` | 云端 → 固件 | 远程命令文本，例如 `STATUS`、`STEPS=0`、`PAGE_TOGGLE` |
| `<prefix>/response` | 固件 → 云端 | 命令结果，例如 `PONG`、`STEPS=42`、`OK STEPS=0`、`ERR UNKNOWN` |

温度/湿度无效时 JSON 中对应字段为 `null`；`step_ok` 表示 MPU6050 是否在线。

### 3. 可在 `<prefix>/cmd` 下发的远程命令

| 命令 | 功能 / 回复 |
|------|-------------|
| `PING` | 回 `PONG` |
| `STATUS` | 在 `/response` 返回当前完整 JSON |
| `TIME?` | 回当前 RTC 时间 `TIME=YYYY-MM-DD HH:MM:SS` |
| `TIME=YYYY-MM-DD HH:MM:SS` | 远程设置 RTC 时间（24 个字符，与串口校时命令相同） |
| `STEPS?` | 查询步数，回 `STEPS=数字` |
| `STEPS=0` | 步数清零，回 `OK STEPS=0` |
| `PAGE=0` / `PAGE=1` / `PAGE_TOGGLE` | 切换 LCD 到温湿度页 / 学生信息页 / 两页互换 |
| `KEY1` 或 `LED_TOGGLE` | 模拟按一下 K1（开关七色灯并切换页面） |
| `KEY2` 或 `BEEP_TOGGLE` | 模拟按一下 K2（播放/停止 SOS 蜂鸣器） |
| `HELP` | 返回全部支持的命令列表 |

### 4. 浏览器仪表盘

直接用浏览器打开 [Tools/mqtt_dashboard.html](Tools/mqtt_dashboard.html)（需要联网加载 mqtt.js CDN）。在页面里填 Broker 的 WebSocket 地址（EMQX Cloud Serverless 是 `wss://<实例地址>:8084/mqtt`）、用户名和密码；连接后可实时看温度、湿度、步数、设备时间和在线状态，并可点击按钮下发上表命令。

### 5. ESP8266 硬件连接

- 使用板载 ESP8266 时，按底板右侧丝印用跳线把 **PB10 → W_RX、PB11 → W_TX、3V3 → W_3V3、GND ↔ GND** 连好（PB10/PB11 是 USART3）。若板上已有对应跳帽/跳线座，请确认已短接。
- 固件自动控制 `WIFI_EN=PB8`（高有效）和 `WIFI_RST=PB9`（低电平复位）。
- 若模块屏/USB 串口占用了 PB10/PB11，请不要接 ESP8266，关闭 `MQTT_ENABLE` 或改用外部 WiFi 模块并重新分配引脚。

### 6. 没有 ESP8266 时的 PC 串口 → MQTT 网关

如果板载 ESP8266 没接线，也可以让电脑做 MQTT 网关：电脑通过 USB 串口读取 DHT11 的温湿度并定时查询时间/步数，再发布到同样的 `<prefix>/telemetry` 主题，同时订阅 `<prefix>/cmd` 把 PING/STATUS/STEPS?/STEPS=0/TIME?/TIME=... 下发给串口固件。

```powershell
pip install -r Tools\requirements-mqtt.txt
python Tools\mqtt_serial_bridge.py --port COM5
```

把 `Tools\mqtt_bridge_config.example.json` 复制为 `Tools\mqtt_bridge_config.json` 后填入自己的串口、Broker、账号信息（该本地文件被 `.gitignore` 忽略）。脚本会自动读取它；TLS 服务器设置 `"tls": true`、端口 8883。可用参数：`--broker`、`--broker-port`、`--tls`、`--prefix`、`--interval`、`--username`、`--password`、`--config`。串口桥接模式只支持上表中通过 USART1 能完成的命令，PAGE 和 KEY 类命令请使用 ESP8266 固件直接连接。

## 计步（外接 MPU6050，晃动计步）

1. 按上表接线：MPU6050 首选 **SCL→PB6、SDA→PB7、VCC→3.3V、GND→GND**；如果仍无应答，可改接备选 **SCL→PB12、SDA→PB13**（JP3 排针的 B12/B13）。注意 PB12/PB13 没有板载上拉，模块必须自带 SCL/SDA 上拉电阻，否则要外接 4.7k~10k 到 3.3V。AD0 悬空/接地为 0x68，接高电平为 0x69；驱动会依次尝试 PB6/PB7、PB12/PB13，并自动交换每组内 SCL/SDA。
2. 上电后 `vStepTask` 初始化 MPU6050（±4g、DLPF 约 44Hz、内部 100Hz），只有读到有效 WHO_AM_I（非 `0x00`/`0xFF`）才打印 `MPU6050 OK: ID=0x68, steps=N`；未找到模块时打印 `MPU6050 no ACK (PB6=.. PB7=.. PB12=.. PB13=..)`（显示两组的实际电平），并继续打印 `I2C scan: ...` 列出总线上有应答的 7 位地址（板载 EEPROM 是 `50`；扫到 `50` 说明 PB6/PB7 的软件 I2C 正常）；能应答但配置失败时打印 `MPU6050 config failed (ID=0x..)`；屏幕步数显示 `--`，并每 1 秒重试。软件 I2C 约 60kHz，兼容 SCL/SDA 接反。实测晃动到某个程度 MPU6050 可能瞬时复位而三轴全读为 0；固件会把全 0/全 FF 的读数视为无效，连续 5 次（约 100ms）无效就自动重新初始化传感器，避免把 0 值当成运动产生假步数。
3. 计步算法在 `bsp_pedometer.c`：每 20ms 分别用一阶低通估计三轴重力分量 `gx/gy/gz`，再求线性加速度向量幅值 `sqrt((ax-gx)²+(ay-gy)²+(az-gz)²)`，无论上下、左右还是前后方向晃动都能检测。幅值超过 `PEDOMETER_SHAKE_RAW`（约 0.104g）记一步并锁定；250ms 内不重复计步，之后只需短暂静止 180ms（低于约 0.055g）即可重新准备；若手持微抖一直达不到静止门槛，最多 1.2s 后也会自动重新准备，避免一次计步后永久锁死。**晃一下通常只记一步**，阈值可按手感调整。
4. 上电或 `STEPS=0` 重置后即可直接响应晃动，不再要求先静止 600ms。每计一步串口会打印 `STEP: 步数 dyn=动态幅值 ax=.. ay=.. az=..`，可据此判断是灵敏度问题还是 MPU6050 没读到；发送 `PED?` 可随时读取最近一次三轴值、动态幅值 `dyn`、`arm`（是否可触发）、`rest`（是否在静止范围）和步数。若 `dyn` 很小，检查传感器固定与上拉；若接近阈值可调低 `PEDOMETER_SHAKE_RAW`。
5. 算法每秒检查一次 RTC 日期：到 00:00 自动把步数从 0 重新统计，当天内复位/重新上电会从备份寄存器继续累计；首次烧录本版本时旧步数记录会一次性重置。
6. 步数持久化：每次计步/清零/跨天都会同时写 BKP_DR4/DR5/DR7（备用）和内部 Flash。Flash 使用最后的两个 2KB 页（`0x0807F000`、`0x0807F800`），链接器 IROM 已缩为 `0x7F000` 预留 4KB；每条记录 20 字节带 magic、序号、步数和取反校验及日期取反校验，顺序追加写，双页轮换，页满才擦除另一页。这样没有 VBAT 纽扣电池也能在关机/重新上电后恢复当天步数；若写入中掉电，只丢弃坏记录，仍会恢复上一条有效记录。上电时若发现 RTC 因掉电回到更早日期（saved_day > today），仍恢复 Flash 中的步数并等待日期前进；只有 RTC 日期真正向前跨天时才清零。`STEPS?` / `STEPS=0` 和 `Tools\sync_pc_time.cmd -ResetSteps` 仍保留，作为可选的手动查询/清零功能，不影响自动统计。
7. 实机测试建议：接好 MPU6050（SCL=PB6、SDA=PB7，3.3V，需上拉）后上电，串口应打印 `MPU6050 OK: ID=0x68`；发送 `PED?` 查看 `dyn`，静止时 `rest=1`，摇动时 `dyn` 通常数千以上、`armed=1` 时步数加 1。若 `PED?` 中三轴值不变，先查接线/供电；若 `dyn` 有变化但峰值低于 850，可适当调低 `PEDOMETER_SHAKE_RAW`，误触发多则调高。

## 说明

- FreeRTOS 使用 SysTick 作为系统节拍（`configTICK_RATE_HZ = 1000`），中断优先级分组为 `NVIC_PriorityGroup_4`；
- DHT11 的微秒/毫秒延时用 TIM2 实现，不依赖 SysTick，与 FreeRTOS 互不冲突；起始信号改用开漏输出并在释放为输入上拉后才计时等待，避免传感器提前拉低时产生总线争用；失败后自动重试 3 次，串口提示 `DHT11 no response (PE6=1)`（未接/未拉低）或 `PE6=0`（线路被拉低）；
- 按键 EXTI 中断优先级设为 6（≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY` 的 5），符合 FreeRTOS 从 ISR 调用 API 的要求；
- LCD 通过 FSMC Bank1 NORSRAM1（命令地址 0x60000000、数据地址 0x60020000）以 16 位总线驱动，自动识别 ILI9341 / ST7789V 并加载对应初始化序列；显示由点阵字库直接绘制，不再依赖 emWin；
- 字库已精简为必要字符子集（19 个 ASCII + 28 个中文/符号字形），不再内置完整 7445 字 GB2312 表；两页 240×320 的 256 色壁纸（各约 77KB）仍在内部 Flash 中。当前最终固件 Code=28116B、RO=157152B、RW=256B、ZI=29072B，Code+RO 约 181KB（可用 IROM 为 508KB，末尾 4KB 预留给步数掉电存储），生成的 HEX 文件 521,881 字节；
- 壁纸（用户提供的两张 Q 版人物图）、暗色渐变、圆角标题条/卡片、装饰线均已烘焙进 `wallpaper_data.c` 的 8 位索引图；`Tools/gen_wallpaper.py` 可重新生成；
- 上电后显示两页壁纸界面，并向 USART1 打印 `LCD ID: 0x9341` 或 `0x8552`，便于确认屏幕控制器；
- 时间来自 STM32F103 内部 RTC（LSE 32.768kHz，起振失败时回退 LSI）；`BSP_RTC_Init` 优先用编译时间初始化，之后由 `Tools/sync_pc_time.ps1` 通过 USART1 与电脑本地时间对齐；
- USART1 接收使用 RXNE 中断 + 128 字节环形缓冲区，发送整帧时关中断避免与 DHT11 上报交叉；步数由 `bsp_pedometer.c` 计算并在第一屏底部卡片第三行实时刷新；
- MPU6050 使用 PB6/PB7 软件 I2C（开漏输出），不占用硬件 I2C 外设，也不影响板载 AT24C02 EEPROM；每次计步及跨天清零后写入 BKP_DR4/DR5/DR7 和内部 Flash 双页追加日志（带校验、掉电安全、擦写均衡）；工程新增 ST 官方库 stm32f10x_flash.c（仅 Flash 持久化需要）。
- MQTT 使用 USART3（PB10/PB11）驱动板载 ESP8266，USART3 接收使用 1024 字节环形缓冲区；ESP8266 进入 TCP 透明模式后由 `bsp_mqtt.c` 直接收发 MQTT 3.1.1 报文，不需要 ESP8266 固件支持 AT+MQTT 命令。FreeRTOS 堆已从 15KB 增加到 24KB 以容纳 MQTT 任务栈和缓冲区；
- DHT11 的 20ms 起始拉低阶段不再关中断，仅在约 4ms 的应答/读数阶段短暂关中断，避免 USART3/ESP8266 接收字节丢失；

> 原理图主控为 STM32F103VET6（野火指南者，512KB Flash / 64KB RAM）；工程器件仍选 STM32F103ZE（同高密度、同 Flash/RAM，代码兼容）。
