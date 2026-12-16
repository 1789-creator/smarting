/**
 * @file    app.c
 * @brief   应用层：K1/K2 控制七色灯和 SOS 蜂鸣器，同时 DHT11 周期上报
 *
 * K1（PA0）：按下开/关七色灯，灯亮时每 500ms 切换一种颜色
 * K2（PC13）：按下开/关 SOS 蜂鸣器
 * DHT11：每 2 秒通过串口自动上报一次温湿度
 */
#include "app.h"
#include <stdio.h>
#include "bsp_time.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_key.h"

/* 七色灯每 500ms 切换一种颜色 */
#define LED_STEP_MS  500U

/* SOS 节奏表长度 */
#define SOS_COUNT    18U

/* DHT11 上报周期 */
#define REPORT_MS    2000U

/* 一个 SOS 节拍：on 表示响/停，ms 表示持续时间 */
typedef struct
{
    uint8_t on;
    uint16_t ms;
} SosStep;

/* SOS：三个短音、三个长音、三个短音，最后停 1.4 s */
static const SosStep s_sos[SOS_COUNT] =
{
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 600},
    {1, 600}, {0, 200}, {1, 600}, {0, 200}, {1, 600}, {0, 600},
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 1400}
};

/* 七色灯开关和当前状态 */
static uint8_t  s_led_on;
static uint32_t s_led_index;
static uint32_t s_led_last_ms;

/* 蜂鸣器开关和当前状态 */
static uint8_t  s_beep_on;
static uint32_t s_sos_index;
static uint32_t s_sos_last_ms;

/* DHT11 上报时间基准 */
static uint32_t s_report_last_ms;

/* K1 按下回调：开启或关闭七色灯 */
static void Led_Toggle(void)
{
    s_led_on = !s_led_on;

    if (s_led_on)
    {
        s_led_index = 0;
        s_led_last_ms = BSP_Time_GetMs();
        BSP_LED_ShowIndex(0);   /* 从红色开始 */
    }
    else
    {
        BSP_LED_Off();
    }
}

/* K2 按下回调：开启或关闭 SOS 蜂鸣器 */
static void Beep_Toggle(void)
{
    s_beep_on = !s_beep_on;

    if (s_beep_on)
    {
        s_sos_index = 0;
        s_sos_last_ms = BSP_Time_GetMs();
        BSP_Beep_On();   /* 立即开始第一声 */
    }
    else
    {
        BSP_Beep_Off();
    }
}

/* 七色灯任务：每 1 秒显示下一种颜色 */
static void Led_Task(void)
{
    if (!s_led_on)
    {
        return;
    }

    if ((BSP_Time_GetMs() - s_led_last_ms) >= LED_STEP_MS)
    {
        s_led_last_ms = BSP_Time_GetMs();
        s_led_index++;
        if (s_led_index >= BSP_LED_COLOR_COUNT)
        {
            s_led_index = 0;
        }
        BSP_LED_ShowIndex((uint8_t)s_led_index);
    }
}

/* 蜂鸣器任务：按 SOS 表顺序控制 PA8 响或停 */
static void Beep_Task(void)
{
    if (!s_beep_on)
    {
        return;
    }

    if ((BSP_Time_GetMs() - s_sos_last_ms) >= s_sos[s_sos_index].ms)
    {
        s_sos_last_ms = BSP_Time_GetMs();
        s_sos_index++;
        if (s_sos_index >= SOS_COUNT)
        {
            s_sos_index = 0;
        }

        if (s_sos[s_sos_index].on)
        {
            BSP_Beep_On();
        }
        else
        {
            BSP_Beep_Off();
        }
    }
}

/* DHT11 上报任务：每 2 秒读一次并发送 */
static void Dht11_Report_Task(void)
{
    uint8_t hi, hd, ti, td;
    char msg[48];

    if ((BSP_Time_GetMs() - s_report_last_ms) < REPORT_MS)
    {
        return;
    }
    s_report_last_ms = BSP_Time_GetMs();

    uint8_t r = DHT11_Read(&hi, &hd, &ti, &td);
    if (r == DHT11_OK)
    {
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
}

/* 初始化所有模块，并注册两个按键的回调 */
void App_Init(void)
{
    BSP_Time_Init();
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_Key_Init();
    BSP_USART_Init();
    DHT11_Init();

    BSP_Key_SetCallback1(Led_Toggle);
    BSP_Key_SetCallback2(Beep_Toggle);

    s_report_last_ms = BSP_Time_GetMs();
    BSP_USART_SendString("DHT11 report on; K1=LED K2=beep\r\n");
}

/* 应用主循环任务，由 main 周期调用 */
void App_Task(void)
{
    Led_Task();
    Beep_Task();
    Dht11_Report_Task();
}
