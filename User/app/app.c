/**
 * @file    app.c
 * @brief   应用层（FreeRTOS）：K1/K2 控制七色灯和 SOS 蜂鸣器，DHT11 周期上报
 *
 * 任务划分：
 *   vLedTask     优先级 2 —— K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色
 *   vBeepTask    优先级 2 —— K2 开关 SOS 蜂鸣器
 *   vDht11Task   优先级 1 —— 每 2 秒读一次 DHT11 并通过串口上报
 *   vTimeSyncTask优先级 1 —— 解析串口校时命令，把 RTC 同步为电脑本地时间
 *   vStepTask    优先级 2 —— 每 20ms 读 MPU6050 三轴加速度并计步
 *   vDisplayTask 优先级 1 —— 用 GB2312 点阵字库在 LCD 上显示温湿度、时间与个人信息
 *   vTouchTask   优先级 1 —— 检测 XPT2046 触摸，触摸屏幕切换页面（等同 K1）
 */
#include "app.h"
#include "app_mqtt.h"
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"
#include "bsp_key.h"
#include "bsp_rtc.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_lcd_text.h"
#include "bsp_touch.h"
#include "bsp_wallpaper.h"
#include "bsp_mpu6050.h"
#include "bsp_pedometer.h"

/* ===== 个人信息（改成你自己的即可，支持中文） ===== */
#define DISPLAY_NAME    "\xE5\xBC\xA0\xE5\x86\x89"
#define DISPLAY_CLASS   "\x32\x34\xE5\xBA\x94\xE7\x94\xA8\xE7\x89\xA9\xE7\x90\x86\x32\xE7\x8F\xAD"
#define DISPLAY_ID      "249051191072"

/* SOS 节奏表长度 */
#define SOS_COUNT   18U

/* 一个 SOS 节拍：on 表示响/停，ms 表示持续时间 */
typedef struct
{
    uint8_t on;
    uint16_t ms;
} SosStep;

/* SOS：三个短音、三个长音、三个短音，最后停 1.4s */
static const SosStep s_sos[SOS_COUNT] =
{
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 600},
    {1, 600}, {0, 200}, {1, 600}, {0, 200}, {1, 600}, {0, 600},
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 1400}
};

/* K1/K2 按键信号量 */
static SemaphoreHandle_t s_k1_sem;
static SemaphoreHandle_t s_k2_sem;

/* 供显示任务读取的 DHT11 数据（放大 10 倍，避免浮点） */
static volatile int16_t s_temp10;
static volatile int16_t s_humi10;
static volatile uint8_t s_dht_valid;

/* LCD 当前显示页面：0 = 温湿度/时间/步数，1 = 姓名/班级/学号 */
static volatile uint8_t s_page;

/* 未检测到 MPU6050 时的步数占位符 */
#define STEP_PLACEHOLDER  "--"

/* MPU6050 在线并完成一次有效读取后置 1；显示任务据此显示步数或 "--" */
static volatile uint8_t s_step_available;

/* 第二屏（个人信息页）固定文字颜色：洋红色，与第一屏的配色区分开 */
#define INFO_PAGE_COLOR   LCD_COL_MAGENTA

/* 壁纸里烘焙好的卡片底色（与 Tools/gen_wallpaper.py 中的颜色一致，文字底色必须相同） */
#define WP_TITLE_BG1   0x10C5   /* 第一屏标题条 */
#define WP_CARD_BG1    0x1927   /* 第一屏温度/湿度卡片 */
#define WP_TIME_BG1    0x10C4   /* 第一屏时间/日期卡片 */
#define WP_TITLE_BG2   0x1885   /* 第二屏标题条 */
#define WP_BAR_BG2     0x20A6   /* 第二屏姓名/班级/学号条 */

/* 七色灯任务：等 K1 按下开灯，500ms 循环变色，再按 K1 关灯 */
static void vLedTask(void *pv)
{
    uint8_t color;

    (void)pv;

    for (;;)
    {
        /* 阻塞等待 K1 按下 */
        if (xSemaphoreTake(s_k1_sem, portMAX_DELAY) == pdTRUE)
        {
            s_page = (uint8_t)(s_page ^ 1U);   /* K1 同时切换 LCD 页面 */
            color = 0;
            BSP_LED_ShowIndex(0);

            for (;;)
            {
                /* 等 500ms；期间再按 K1 则关灯退出 */
                if (xSemaphoreTake(s_k1_sem, pdMS_TO_TICKS(500)) == pdTRUE)
                {
                    s_page = (uint8_t)(s_page ^ 1U);   /* K1 同时切换 LCD 页面 */
                    BSP_LED_Off();
                    break;
                }
                color = (uint8_t)((color + 1) % BSP_LED_COLOR_COUNT);
                BSP_LED_ShowIndex(color);
            }
        }
    }
}

/* 蜂鸣器任务：等 K2 按下播放 SOS，再按 K2 提前停止 */
static void vBeepTask(void *pv)
{
    uint32_t i;

    (void)pv;

    for (;;)
    {
        if (xSemaphoreTake(s_k2_sem, portMAX_DELAY) == pdTRUE)
        {
            for (i = 0; i < SOS_COUNT; i++)
            {
                if (s_sos[i].on)
                {
                    BSP_Beep_On();
                }
                else
                {
                    BSP_Beep_Off();
                }

                if (xSemaphoreTake(s_k2_sem, pdMS_TO_TICKS(s_sos[i].ms)) == pdTRUE)
                {
                    BSP_Beep_Off();   /* 再按 K2 提前停止 */
                    break;
                }
            }
            BSP_Beep_Off();
        }
    }
}

/* DHT11 任务：每 2 秒采集并上报 */
static void vDht11Task(void *pv)
{
    uint8_t hi, hd, ti, td;
    uint8_t r = DHT11_ERR_NOACK;
    uint8_t tries;
    char msg[48];

    (void)pv;

    for (;;)
    {
        /* 每次上报最多尝试 3 次，间隔 100ms，兼容上电稳定较慢或偶发时序误差 */
        for (tries = 0U; tries < 3U; tries++)
        {
            r = DHT11_Read(&hi, &hd, &ti, &td);
            if (r == DHT11_OK)
            {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }

        if (r == DHT11_OK)
        {
            s_temp10 = (int16_t)(ti * 10 + td);
            s_humi10 = (int16_t)(hi * 10 + hd);
            s_dht_valid = 1;
            sprintf(msg, "T:%d.%dC H:%d.%d%%\r\n", ti, td, hi, hd);
        }
        else if (r == DHT11_ERR_NOACK)
        {
            s_dht_valid = 0U;
            sprintf(msg, "DHT11 no response (PE6=%u)\r\n", (unsigned int)DHT11_GetPinLevel());
        }
        else
        {
            s_dht_valid = 0U;
            sprintf(msg, "DHT11 checksum error\r\n");
        }
        BSP_USART_SendString(msg);

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* 串口校时任务：电脑发送 "TIME=YYYY-MM-DD HH:MM:SS\n"（本地时间）后更新 RTC */
static uint8_t TimeSync_Parse2(const char *p, uint8_t *out)
{
    if ((p[0] < '0') || (p[0] > '9') || (p[1] < '0') || (p[1] > '9'))
    {
        return 0U;
    }
    *out = (uint8_t)(((p[0] - '0') * 10) + (p[1] - '0'));
    return 1U;
}

/* 解析 "TIME=YYYY-MM-DD HH:MM:SS"（24 字符），串口和 MQTT 共用 */
static uint8_t App_ParseDateTime(const char *line, uint16_t *year,
                                 uint8_t *month, uint8_t *day, uint8_t *hour,
                                 uint8_t *minute, uint8_t *second)
{
    if ((strlen(line) != 24U) ||
        (line[9] != '-') || (line[12] != '-') || (line[15] != ' ') ||
        (line[18] != ':') || (line[21] != ':') ||
        (line[5] < '0') || (line[5] > '9') || (line[6] < '0') || (line[6] > '9') ||
        (line[7] < '0') || (line[7] > '9') || (line[8] < '0') || (line[8] > '9'))
    {
        return 0U;
    }
    if ((TimeSync_Parse2(&line[10], month) == 0U) ||
        (TimeSync_Parse2(&line[13], day) == 0U) ||
        (TimeSync_Parse2(&line[16], hour) == 0U) ||
        (TimeSync_Parse2(&line[19], minute) == 0U) ||
        (TimeSync_Parse2(&line[22], second) == 0U))
    {
        return 0U;
    }
    *year = (uint16_t)(((line[5] - '0') * 1000) + ((line[6] - '0') * 100) +
                       ((line[7] - '0') * 10) + (line[8] - '0'));
    return 1U;
}

static void TimeSync_HandleLine(const char *line)
{
    char msg[128];
    uint16_t year;
    uint8_t month, day, hour, minute, second;

    if (strcmp(line, "TIME?") == 0)
    {
        BSP_RTC_GetDateTime(&year, &month, &day, &hour, &minute, &second);
        sprintf(msg, "TIME: %04d-%02d-%02d %02d:%02d:%02d\r\n",
                (int)year, (int)month, (int)day, (int)hour, (int)minute, (int)second);
        BSP_USART_SendString(msg);
        return;
    }

    /* 计步调试：返回最近一次三轴原始值、动态幅值、armed/resting 与步数 */
    if (strcmp(line, "PED?") == 0)
    {
        BSP_Pedometer_Debug_t ped;
        BSP_Pedometer_GetDebug(&ped);
        sprintf(msg, "PED: ax=%d ay=%d az=%d dyn=%lu arm=%u rest=%u steps=%lu\r\n",
                (int)ped.ax, (int)ped.ay, (int)ped.az, (unsigned long)ped.dyn,
                (unsigned int)ped.armed, (unsigned int)ped.resting,
                (unsigned long)ped.steps);
        BSP_USART_SendString(msg);
        return;
    }

    if (strcmp(line, "STEPS?") == 0)
    {
        sprintf(msg, "STEPS: %lu\r\n", (unsigned long)BSP_Pedometer_GetSteps());
        BSP_USART_SendString(msg);
        return;
    }

    if (strcmp(line, "STEPS=0") == 0)
    {
        BSP_Pedometer_Reset();
        BSP_USART_SendString("STEPS OK: 0\r\n");
        return;
    }

    if (strncmp(line, "TIME=", 5U) != 0)
    {
        return;   /* 其他串口文本忽略，不影响 DHT11 上报 */
    }

    if (App_ParseDateTime(line, &year, &month, &day, &hour, &minute, &second) == 0U)
    {
        BSP_USART_SendString("TIME ERR\r\n");
        return;
    }

    if (BSP_RTC_SetDateTime(year, month, day, hour, minute, second) == 0U)
    {
        BSP_USART_SendString("TIME ERR\r\n");
        return;
    }

    BSP_RTC_GetDateTime(&year, &month, &day, &hour, &minute, &second);
    sprintf(msg, "TIME OK: %04d-%02d-%02d %02d:%02d:%02d\r\n",
            (int)year, (int)month, (int)day, (int)hour, (int)minute, (int)second);
    BSP_USART_SendString(msg);
}

static void vTimeSyncTask(void *pv)
{
    char line[40];
    uint8_t len = 0U;
    int ch;

    (void)pv;

    for (;;)
    {
        while ((ch = BSP_USART_ReadByte()) >= 0)
        {
            if (ch == '\r')
            {
                continue;
            }
            if (ch == '\n')
            {
                line[len] = '\0';
                if (len != 0U)
                {
                    TimeSync_HandleLine(line);
                }
                len = 0U;
            }
            else if (len < (uint8_t)(sizeof(line) - 1U))
            {
                line[len++] = (char)ch;
            }
            else
            {
                len = 0U;   /* 收到超长垃圾数据：丢弃这一行 */
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/* 计步任务：MPU6050 每 20ms 采样一次（50Hz），晃一下单片机计一步，停稳后才能计下一步。
 * 传感器未连接/读取失败时每 1s 重试，屏幕步数显示 "--"；恢复后自动继续计步。 */
#define STEP_SAMPLE_MS   20U
#define STEP_FAIL_LIMIT  5U

static void vStepTask(void *pv)
{
    int16_t ax, ay, az;
    uint8_t ready = 0U;
    uint8_t warned = 0U;
    uint8_t fail_count = 0U;
    uint8_t mpu_id;
    uint8_t bus_lines;
    uint8_t alt_lines;
    uint8_t scan_count;
    uint8_t scan_addrs[4];
    uint8_t i;
    int pos;
    uint32_t now_ms;
    uint32_t steps_before;
    BSP_Pedometer_Debug_t ped;
    TickType_t last_wake;
    char msg[112];

    (void)pv;

    for (;;)
    {
        if (ready == 0U)
        {
            s_step_available = 0U;
            if (MPU6050_Init() != 0U)
            {
                ready = 1U;
                fail_count = 0U;
                warned = 0U;
                sprintf(msg, "MPU6050 OK: ID=0x%02X, steps=%lu\r\n",
                        (unsigned int)MPU6050_GetDeviceId(),
                        (unsigned long)BSP_Pedometer_GetSteps());
                BSP_USART_SendString(msg);
                vTaskDelay(pdMS_TO_TICKS(50));   /* 等模块内部数据稳定后再取第一个样本 */
                last_wake = xTaskGetTickCount();
            }
            else
            {
                if (warned == 0U)
                {
                    mpu_id = MPU6050_GetDeviceId();
                    if (MPU6050_IsPresent() != 0U)
                    {
                        sprintf(msg, "MPU6050 config failed (ID=0x%02X)\r\n", (unsigned int)mpu_id);
                        BSP_USART_SendString(msg);
                    }
                    else
                    {
                        bus_lines = MPU6050_GetBusLines();
                        alt_lines = MPU6050_GetAltBusLines();
                        sprintf(msg, "MPU6050 no ACK (PB6=%u PB7=%u PB12=%u PB13=%u)\r\n",
                                (unsigned int)((bus_lines >> 1) & 1U),
                                (unsigned int)(bus_lines & 1U),
                                (unsigned int)((alt_lines >> 1) & 1U),
                                (unsigned int)(alt_lines & 1U));
                        BSP_USART_SendString(msg);

                        /* 扫描总线上有应答的地址：0x50 是板载 EEPROM，
                         * 能扫到 0x50 说明 PB6/PB7 的软件 I2C 时序工作正常，
                         * 问题在 MPU6050 本身或它的接线/供电。 */
                        scan_count = MPU6050_ScanBus(scan_addrs, 4U);
                        if (scan_count == 0U)
                        {
                            BSP_USART_SendString("I2C scan: none\r\n");
                        }
                        else
                        {
                            pos = sprintf(msg, "I2C scan:");
                            for (i = 0U; i < scan_count; i++)
                            {
                                pos += sprintf(msg + pos, " %02X", (unsigned int)scan_addrs[i]);
                            }
                            sprintf(msg + pos, "\r\n");
                            BSP_USART_SendString(msg);
                        }
                    }
                    warned = 1U;
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
        }

        if (MPU6050_ReadAccel(&ax, &ay, &az) != 0U)
        {
            now_ms = (uint32_t)xTaskGetTickCount() * (uint32_t)portTICK_PERIOD_MS;
            steps_before = BSP_Pedometer_GetSteps();
            (void)BSP_Pedometer_Update(ax, ay, az, now_ms);
            if (BSP_Pedometer_GetSteps() != steps_before)
            {
                BSP_Pedometer_GetDebug(&ped);
                sprintf(msg, "STEP: %lu dyn=%lu ax=%d ay=%d az=%d\r\n",
                        (unsigned long)ped.steps, (unsigned long)ped.dyn,
                        (int)ped.ax, (int)ped.ay, (int)ped.az);
                BSP_USART_SendString(msg);
            }
            fail_count = 0U;
            s_step_available = 1U;
        }
        else
        {
            if (fail_count < 255U)
            {
                fail_count++;
            }
            if (fail_count >= STEP_FAIL_LIMIT)
            {
                ready = 0U;
                s_step_available = 0U;
                warned = 0U;
            }
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(STEP_SAMPLE_MS));
    }
}

/* 显示任务：直接用点阵字库绘制（不依赖 emWin）
 *   页面 0：DHT11 温湿度 + 时间/日期 + 步数
 *   页面 1：姓名 / 班级 / 学号
 * 每按一次 K1 在两个页面之间切换。 */
static void vDisplayTask(void *pv)
{
    char buf[32];
    char prev_t[16] = "";
    char prev_h[16] = "";
    char prev_tm[16] = "";
    char prev_dt[16] = "";
    char prev_step[16] = "";
    int16_t t, h;
    uint16_t year;
    uint8_t month, day, hour, minute, second;
    uint8_t page;
    uint8_t drawn = 0xFF;
    uint16_t info_color = INFO_PAGE_COLOR;

    (void)pv;

    for (;;)
    {
        page = s_page;

        /* 页面发生变化时，重画该页：先铺整屏壁纸，再叠加文字 */
        if (page != drawn)
        {
            drawn = page;
            prev_t[0] = '\0';
            prev_h[0] = '\0';
            prev_tm[0] = '\0';
            prev_dt[0] = '\0';
            prev_step[0] = '\0';

            BSP_Wallpaper_Show(page);

            if (page == 0)
            {
                /* 页面 0：标题 + 温度/湿度卡片 + 时间/日期卡片（位置对应壁纸里烘焙的卡片） */
                LCD_Text_DispString(26, 13, "\x44\x48\x54\x31\x31\x20\xE6\xB8\xA9\xE6\xB9\xBF\xE5\xBA\xA6\xE7\x9B\x91\xE6\xB5\x8B", LCD_COL_WHITE, WP_TITLE_BG1);

                LCD_Text_DispString(26, 202, "\xE6\xB8\xA9\xE5\xBA\xA6\xEF\xBC\x9A", LCD_COL_YELLOW, WP_CARD_BG1);
                LCD_Text_DispString(142, 202, "\xE6\xB9\xBF\xE5\xBA\xA6\xEF\xBC\x9A", LCD_COL_GREEN, WP_CARD_BG1);

                LCD_Text_DispString(16, 257, "\xE6\x97\xB6\xE9\x97\xB4\xEF\xBC\x9A", LCD_COL_CYAN, WP_TIME_BG1);
                LCD_Text_DispString(16, 275, "\xE6\x97\xA5\xE6\x9C\x9F\xEF\xBC\x9A", LCD_COL_CYAN, WP_TIME_BG1);

                /* 步数显示区：数值在下面刷新代码中动态更新 */
                LCD_Text_DispString(16, 293, "\xE6\xAD\xA5\xE6\x95\xB0\xEF\xBC\x9A", LCD_COL_YELLOW, WP_TIME_BG1);
            }
            else
            {
                /* 页面 1：姓名 / 班级 / 学号，固定用洋红色（与第一屏不同） */
                info_color = INFO_PAGE_COLOR;

                LCD_Text_DispString(26, 13, "\xE5\xAD\xA6\xE7\x94\x9F\xE4\xBF\xA1\xE6\x81\xAF", info_color, WP_TITLE_BG2);

                LCD_Text_DispString(26, 205, "\xE5\xA7\x93\xE5\x90\x8D\xEF\xBC\x9A", info_color, WP_BAR_BG2);
                LCD_Text_DispString(74, 205, DISPLAY_NAME, info_color, WP_BAR_BG2);

                LCD_Text_DispString(26, 247, "\xE7\x8F\xAD\xE7\xBA\xA7\xEF\xBC\x9A", info_color, WP_BAR_BG2);
                LCD_Text_DispString(74, 247, DISPLAY_CLASS, info_color, WP_BAR_BG2);

                LCD_Text_DispString(26, 289, "\xE5\xAD\xA6\xE5\x8F\xB7\xEF\xBC\x9A", info_color, WP_BAR_BG2);
                LCD_Text_DispString(74, 289, DISPLAY_ID, info_color, WP_BAR_BG2);
            }
        }

        /* 页面 0 才需要刷新温湿度、时间/日期与步数 */
        if (page == 0)
        {
            if (s_dht_valid)
            {
                t = s_temp10;
                sprintf(buf, "\x25\x64\x2E\x25\x64\xE2\x84\x83", (int)(t / 10), (int)(t % 10));
            }
            else
            {
                sprintf(buf, "\x2D\x2D\x2E\x2D\xE2\x84\x83");
            }
            if (strcmp(buf, prev_t) != 0)
            {
                strcpy(prev_t, buf);
                LCD_Text_FillRect(26, 224, 62, 16, WP_CARD_BG1);
                LCD_Text_DispString(26, 224, buf, LCD_COL_ORANGE, WP_CARD_BG1);
            }

            if (s_dht_valid)
            {
                h = s_humi10;
                sprintf(buf, "%d.%d%%", (int)(h / 10), (int)(h % 10));
            }
            else
            {
                sprintf(buf, "--.-%%");
            }
            if (strcmp(buf, prev_h) != 0)
            {
                strcpy(prev_h, buf);
                LCD_Text_FillRect(142, 224, 62, 16, WP_CARD_BG1);
                LCD_Text_DispString(142, 224, buf, LCD_COL_GREEN, WP_CARD_BG1);
            }

            BSP_RTC_GetDateTime(&year, &month, &day, &hour, &minute, &second);
            sprintf(buf, "%02d:%02d:%02d", hour, minute, second);
            if (strcmp(buf, prev_tm) != 0)
            {
                strcpy(prev_tm, buf);
                LCD_Text_FillRect(64, 257, 84, 16, WP_TIME_BG1);
                LCD_Text_DispString(64, 257, buf, LCD_COL_WHITE, WP_TIME_BG1);
            }

            sprintf(buf, "%04d-%02d-%02d", year, month, day);
            if (strcmp(buf, prev_dt) != 0)
            {
                strcpy(prev_dt, buf);
                LCD_Text_FillRect(64, 275, 104, 16, WP_TIME_BG1);
                LCD_Text_DispString(64, 275, buf, LCD_COL_GRAY, WP_TIME_BG1);
            }

            if (s_step_available != 0U)
            {
                sprintf(buf, "%lu", (unsigned long)BSP_Pedometer_GetSteps());
            }
            else
            {
                strcpy(buf, STEP_PLACEHOLDER);
            }
            if (strcmp(buf, prev_step) != 0)
            {
                strcpy(prev_step, buf);
                LCD_Text_FillRect(64, 293, 150, 16, WP_TIME_BG1);
                LCD_Text_DispString(64, 293, buf, LCD_COL_GREEN, WP_TIME_BG1);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

/* 触摸任务：检测 XPT2046 的 PENIRQ，消抖后触摸一次切换一页（和 K1 一样） */
static void vTouchTask(void *pv)
{
    uint8_t down_count = 0;
    uint8_t toggled = 0;

    (void)pv;

    for (;;)
    {
        if (BSP_Touch_IsPressed())
        {
            if (down_count < 3U)
            {
                down_count++;
            }
            if ((down_count >= 3U) && (toggled == 0U))
            {
                toggled = 1U;
                s_page = (uint8_t)(s_page ^ 1U);   /* 触摸屏幕切换页面 */
            }
        }
        else
        {
            down_count = 0;   /* 松开后重新允许下一次触发 */
            toggled = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/* 读取当前设备状态，供 MQTT 任务打包上报 */
void App_GetTelemetry(AppTelemetry_t *out)
{
    if (out == 0)
    {
        return;
    }
    out->dht_valid = s_dht_valid;
    out->temp10 = s_temp10;
    out->humi10 = s_humi10;
    out->steps = BSP_Pedometer_GetSteps();
    out->step_available = s_step_available;
    out->page = s_page;
    BSP_RTC_GetDateTime(&out->year, &out->month, &out->day,
                        &out->hour, &out->minute, &out->second);
}

/* MQTT 远程命令处理（与串口命令独立，结果写入 reply 由 MQTT 任务发布） */
uint8_t App_RemoteCommand(const char *cmd, char *reply, uint16_t reply_size)
{
    uint16_t year;
    uint8_t month, day, hour, minute, second;

    if ((cmd == 0) || (reply == 0) || (reply_size == 0U))
    {
        return 0U;
    }
    reply[0] = '\0';

    if (strcmp(cmd, "PING") == 0)
    {
        snprintf(reply, reply_size, "PONG");
        return 1U;
    }
    if (strcmp(cmd, "STEPS?") == 0)
    {
        snprintf(reply, reply_size, "STEPS=%lu", (unsigned long)BSP_Pedometer_GetSteps());
        return 1U;
    }
    if (strcmp(cmd, "STEPS=0") == 0)
    {
        BSP_Pedometer_Reset();
        snprintf(reply, reply_size, "OK STEPS=0");
        return 1U;
    }
    if (strcmp(cmd, "TIME?") == 0)
    {
        BSP_RTC_GetDateTime(&year, &month, &day, &hour, &minute, &second);
        snprintf(reply, reply_size, "TIME=%04u-%02u-%02u %02u:%02u:%02u",
                 (unsigned int)year, (unsigned int)month, (unsigned int)day,
                 (unsigned int)hour, (unsigned int)minute, (unsigned int)second);
        return 1U;
    }
    if (strcmp(cmd, "PAGE=0") == 0)
    {
        s_page = 0U;
        snprintf(reply, reply_size, "OK PAGE=0");
        return 1U;
    }
    if (strcmp(cmd, "PAGE=1") == 0)
    {
        s_page = 1U;
        snprintf(reply, reply_size, "OK PAGE=1");
        return 1U;
    }
    if (strcmp(cmd, "PAGE_TOGGLE") == 0)
    {
        s_page = (uint8_t)(s_page ^ 1U);
        snprintf(reply, reply_size, "OK PAGE=%u", (unsigned int)s_page);
        return 1U;
    }
    if ((strcmp(cmd, "KEY1") == 0) || (strcmp(cmd, "LED_TOGGLE") == 0))
    {
        if (s_k1_sem == 0)
        {
            return 0U;
        }
        (void)xSemaphoreGive(s_k1_sem);
        snprintf(reply, reply_size, "OK KEY1");
        return 1U;
    }
    if ((strcmp(cmd, "KEY2") == 0) || (strcmp(cmd, "BEEP_TOGGLE") == 0))
    {
        if (s_k2_sem == 0)
        {
            return 0U;
        }
        (void)xSemaphoreGive(s_k2_sem);
        snprintf(reply, reply_size, "OK KEY2");
        return 1U;
    }
    if (strncmp(cmd, "TIME=", 5U) == 0)
    {
        if ((App_ParseDateTime(cmd, &year, &month, &day, &hour, &minute, &second) == 0U) ||
            (BSP_RTC_SetDateTime(year, month, day, hour, minute, second) == 0U))
        {
            snprintf(reply, reply_size, "ERR TIME FORMAT/RANGE");
            return 0U;
        }
        snprintf(reply, reply_size, "OK TIME=%04u-%02u-%02u %02u:%02u:%02u",
                 (unsigned int)year, (unsigned int)month, (unsigned int)day,
                 (unsigned int)hour, (unsigned int)minute, (unsigned int)second);
        return 1U;
    }

    snprintf(reply, reply_size, "ERR UNKNOWN");
    return 0U;
}

/* 初始化外设、创建信号量与任务 */
void App_Init(void)
{
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_USART_Init();
    DHT11_Init();
    BSP_RTC_Init();
    BSP_Pedometer_Init();
    ILI9341_Init();          /* 初始化 LCD 并读取控制器 ID */
    BSP_Touch_Init();        /* XPT2046 触摸引脚：PD13/PE0/PE2/PE3/PE4 */
    {
        char lcdmsg[32];
        sprintf(lcdmsg, "LCD ID: 0x%04X\r\n", lcdid);
        BSP_USART_SendString(lcdmsg);
    }

    s_k1_sem = xSemaphoreCreateBinary();
    s_k2_sem = xSemaphoreCreateBinary();
    BSP_Key_Init(s_k1_sem, s_k2_sem);

    xTaskCreate(vLedTask, "led",   configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    xTaskCreate(vBeepTask, "beep", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    xTaskCreate(vDht11Task, "dht", configMINIMAL_STACK_SIZE * 3, NULL, 1, NULL);
    xTaskCreate(vTimeSyncTask, "time", configMINIMAL_STACK_SIZE * 3, NULL, 1, NULL);
    xTaskCreate(vStepTask, "step", configMINIMAL_STACK_SIZE * 4, NULL, 2, NULL);
    xTaskCreate(vDisplayTask, "disp", configMINIMAL_STACK_SIZE * 4, NULL, 1, NULL);
    xTaskCreate(vTouchTask, "touch", configMINIMAL_STACK_SIZE * 2, NULL, 1, NULL);
    App_MqttInit();

    BSP_USART_SendString("FreeRTOS: K1=LED K2=beep Touch=page Steps=MPU6050 TimeSync=UART\r\n");
}
