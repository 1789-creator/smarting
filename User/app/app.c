/**
 * @file    app.c
 * @brief   应用层（FreeRTOS）：K1/K2 控制七色灯和 SOS 蜂鸣器，DHT11 周期上报
 *
 * 任务划分：
 *   vLedTask    优先级 2 —— K1 开关七色灯（同时切换 LCD 页面），灯亮时每 500ms 循环变色
 *   vBeepTask   优先级 2 —— K2 开关 SOS 蜂鸣器
 *   vDht11Task  优先级 1 —— 每 2 秒读一次 DHT11 并通过串口上报
 *   vDisplayTask 优先级 1 —— 用 STemWin 在 LCD 上显示温湿度与日期时间
 */
#include "app.h"
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "GUI.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"
#include "bsp_key.h"
#include "bsp_rtc.h"
#include "bsp_ili9341_lcd.h"

/* ===== 个人信息（改成你自己的即可） =====
 * 注意：emWin 自带字体只含 ASCII，姓名/班级请先用拼音或英文填写；
 *       如需显示中文，需要另外添加中文字库。 */
#define DISPLAY_NAME    "Zhang Ran"
#define DISPLAY_CLASS   "Class 2"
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

/* LCD 当前显示页面：0 = 温湿度/时间，1 = 姓名/班级/学号 */
static volatile uint8_t s_page;

/* 个人信息页的字体颜色循环表：每次切换到第二屏时换一种颜色 */
static const int s_info_colors[] =
{
    GUI_RED, GUI_GREEN, GUI_BLUE, GUI_YELLOW,
    GUI_MAGENTA, GUI_CYAN, GUI_ORANGE, GUI_WHITE
};
#define INFO_COLOR_COUNT   ((uint8_t)(sizeof(s_info_colors) / sizeof(s_info_colors[0])))
static uint8_t s_info_color_index;

/* 七色灯任务：等 K1 按下开灯，500ms 循环变色，再按 K1 关灯 */
static void vLedTask(void *pv)
{
    uint8_t color;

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
    uint8_t r;
    char msg[48];

    for (;;)
    {
        r = DHT11_Read(&hi, &hd, &ti, &td);
        if (r == DHT11_OK)
        {
            s_temp10 = (int16_t)(ti * 10 + td);
            s_humi10 = (int16_t)(hi * 10 + hd);
            s_dht_valid = 1;
            sprintf(msg, "T:%d.%dC H:%d.%d%%\r\n", ti, td, hi, hd);
        }
        else if (r == DHT11_ERR_NOACK)
        {
            sprintf(msg, "DHT11 no response (check wire/power)\r\n");
        }
        else
        {
            sprintf(msg, "DHT11 checksum error\r\n");
        }
        BSP_USART_SendString(msg);

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* 显示任务：用 STemWin 在 LCD 上显示页面
 *   页面 0：DHT11 温湿度 + 时间/日期
 *   页面 1：姓名 / 班级 / 学号
 * 每按一次 K1 在两个页面之间切换。 */
static void vDisplayTask(void *pv)
{
    char buf[32];
    int16_t t, h;
    uint16_t year;
    uint8_t month, day, hour, minute, second;
    uint8_t page;
    uint8_t drawn = 0xFF;
    int info_color = GUI_WHITE;

    GUI_Init();                       /* 初始化 emWin，内部会调用 ILI9341_Init 点亮屏幕 */
    GUI_SetBkColor(GUI_BLACK);
    GUI_Clear();

    for (;;)
    {
        page = s_page;

        /* 页面发生变化时，重画该页的固定内容 */
        if (page != drawn)
        {
            drawn = page;
            GUI_SetBkColor(GUI_BLACK);
            GUI_Clear();

            if (page == 1)
            {
                /* 每次切换到个人信息页，换一种字体颜色 */
                info_color = s_info_colors[s_info_color_index];
                s_info_color_index = (uint8_t)((s_info_color_index + 1U) % INFO_COLOR_COUNT);
            }

            if (page == 0)
            {
                /* 页面 0：温湿度 + 时间/日期 */
                GUI_SetColor(GUI_WHITE);
                GUI_SetFont(&GUI_Font16B_1);
                GUI_DispStringAt("DHT11 Monitor", 20, 12);

                GUI_SetColor(GUI_GRAY);
                GUI_DrawHLine(40, 10, 230);

                GUI_SetColor(GUI_YELLOW);
                GUI_DispStringAt("Temp:", 15, 70);
                GUI_DispStringAt("Humi:", 15, 125);
                GUI_SetColor(GUI_CYAN);
                GUI_DispStringAt("Time:", 15, 180);
                GUI_SetColor(GUI_LIGHTGRAY);
                GUI_DispStringAt("Date:", 15, 235);
            }
            else
            {
                /* 页面 1：姓名 / 班级 / 学号 */
                GUI_SetColor(info_color);
                GUI_SetFont(&GUI_Font16B_1);
                GUI_DispStringAt("Student Info", 20, 20);

                GUI_SetColor(GUI_GRAY);
                GUI_DrawHLine(48, 10, 230);

                GUI_SetColor(info_color);
                GUI_DispStringAt("Name:", 15, 90);
                GUI_DispStringAt("Class:", 15, 150);
                GUI_DispStringAt("ID:", 15, 210);

                /* 个人信息内容（修改 DISPLAY_NAME / DISPLAY_CLASS / DISPLAY_ID 宏） */
                GUI_DispStringAt(DISPLAY_NAME, 15, 115);
                GUI_DispStringAt(DISPLAY_CLASS, 15, 175);
                GUI_DispStringAt(DISPLAY_ID, 15, 235);
            }
        }

        /* 页面 0 才需要刷新温湿度与时间 */
        if (page == 0)
        {
            GUI_SetFont(&GUI_Font24B_1);

            if (s_dht_valid)
            {
                GUI_SetColor(GUI_ORANGE);
                t = s_temp10;
                sprintf(buf, "%2d.%d C ", (int)(t / 10), (int)(t % 10));
            }
            else
            {
                GUI_SetColor(GUI_GRAY);
                sprintf(buf, " --.- C ");
            }
            GUI_DispStringAt(buf, 85, 70);

            if (s_dht_valid)
            {
                GUI_SetColor(GUI_GREEN);
                h = s_humi10;
                sprintf(buf, "%2d.%d %% ", (int)(h / 10), (int)(h % 10));
            }
            else
            {
                GUI_SetColor(GUI_GRAY);
                sprintf(buf, " --.- %% ");
            }
            GUI_DispStringAt(buf, 85, 125);

            GUI_SetColor(GUI_WHITE);
            BSP_RTC_GetDateTime(&year, &month, &day, &hour, &minute, &second);
            sprintf(buf, "%02d:%02d:%02d", hour, minute, second);
            GUI_DispStringAt(buf, 85, 180);

            GUI_SetFont(&GUI_Font16B_1);
            GUI_SetColor(GUI_LIGHTGRAY);
            sprintf(buf, "%04d-%02d-%02d", year, month, day);
            GUI_DispStringAt(buf, 85, 235);
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

/* 初始化外设、创建信号量与任务 */
void App_Init(void)
{
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_USART_Init();
    DHT11_Init();
    BSP_RTC_Init();
    ILI9341_Init();          /* 先初始化 LCD 并读取控制器 ID（供 emWin 选颜色格式） */
    ILI9341_FillScreen(0xF800);   /* 上电自检：全屏刷红 */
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
    xTaskCreate(vDisplayTask, "disp", configMINIMAL_STACK_SIZE * 12, NULL, 1, NULL);

    BSP_USART_SendString("FreeRTOS: K1=LED K2=beep\r\n");
}
