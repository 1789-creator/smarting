/**
 * @file    app.c
 * @brief   应用层：实现七色灯循环和 SOS 蜂鸣器的状态机
 */
#include "app.h"
#include "bsp_time.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_key.h"
#include "bsp_usart.h"

/* 七色灯每 1 秒切换一种颜色 */
#define LED_STEP_MS  1000U

/* SOS 节奏表长度 */
#define SOS_COUNT    18U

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

/* 初始化所有模块，并注册两个按键的回调 */
void App_Init(void)
{
    BSP_Time_Init();
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_Key_Init();

    BSP_Key_SetCallback1(Led_Toggle);
    BSP_Key_SetCallback2(Beep_Toggle);

    /* 初始化串口并打印提示信息 */
    BSP_USART_Init();
    BSP_USART_SendString("==== Task06 USART1 RXNE interrupt echo ====\r\n");
    BSP_USART_SendString("Baud 115200 8-N-1. Type a char, MCU echoes it back.\r\n");
    BSP_USART_SendString("KEY1 toggles LED, KEY2 toggles BEEP (task5 kept).\r\n");
}

/* 应用主循环任务，由 main 周期调用 */
void App_Task(void)
{
    BSP_Time_Poll();        /* 轮询更新 1 ms 时基，不使用 SysTick 中断 */
    BSP_USART_EchoTask();   /* 回显最后输入的字符 */
    Led_Task();
    Beep_Task();
}
