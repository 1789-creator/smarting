/**
 * @file    app.c
 * @brief   应用层：上位机串口命令控制七色灯和 SOS 蜂鸣器
 *
 * 命令表：
 *   '0' 关灯
 *   '1' 红  '2' 绿  '3' 蓝  '4' 黄  '5' 紫  '6' 青  '7' 白  —— 200ms 一亮一灭
 *   '8' 蜂鸣器(SOS) 开/关
 */
#include "app.h"
#include "bsp_time.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"

/* 灯闪烁周期：200ms 亮，200ms 灭 */
#define BLINK_MS      200U

/* SOS 节奏表长度 */
#define SOS_COUNT     18U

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

/* 灯状态 */
static uint8_t  s_led_on;        /* 是否闪烁 */
static uint8_t  s_color;         /* 当前颜色下标 0..6 */
static uint8_t  s_led_phase;     /* 当前亮(1)/灭(0) */
static uint32_t s_led_last_ms;

/* 蜂鸣器状态 */
static uint8_t  s_beep_on;
static uint32_t s_sos_index;
static uint32_t s_sos_last_ms;

/* 切换蜂鸣器 SOS */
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

/* 上位机命令分发 */
static void Usart_Cmd(uint8_t ch)
{
    if ((ch >= '1') && (ch <= '7'))
    {
        s_led_on = 1;
        s_color = (uint8_t)(ch - '1');
        s_led_phase = 1;
        s_led_last_ms = BSP_Time_GetMs();
        BSP_LED_ShowIndex(s_color);   /* 先亮 */
    }
    else if (ch == '0')
    {
        s_led_on = 0;
        BSP_LED_Off();
    }
    else if (ch == '8')
    {
        Beep_Toggle();
    }
}

/* 灯任务：以 200ms 间隔一亮一灭 */
static void Led_Task(void)
{
    if (!s_led_on)
    {
        return;
    }

    if ((BSP_Time_GetMs() - s_led_last_ms) >= BLINK_MS)
    {
        s_led_last_ms = BSP_Time_GetMs();
        s_led_phase = !s_led_phase;

        if (s_led_phase)
        {
            BSP_LED_ShowIndex(s_color);
        }
        else
        {
            BSP_LED_Off();
        }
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

/* 初始化所有模块并注册串口命令回调 */
void App_Init(void)
{
    BSP_Time_Init();
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_USART_Init();
    BSP_USART_SetCmdCallback(Usart_Cmd);

    BSP_USART_SendString("CMD: 0=off 1-7=color(200ms blink) 8=beep\r\n");
}

/* 应用主循环任务，由 main 周期调用 */
void App_Task(void)
{
    Led_Task();
    Beep_Task();
}
