/**
 * @file    app.c
 * @brief   应用层（FreeRTOS）：K1/K2 控制七色灯和 SOS 蜂鸣器，DHT11 周期上报
 *
 * 任务划分：
 *   vLedTask    优先级 2 —— K1 开关七色灯，灯亮时每 500ms 循环变色
 *   vBeepTask   优先级 2 —— K2 开关 SOS 蜂鸣器
 *   vDht11Task  优先级 1 —— 每 2 秒读一次 DHT11 并通过串口上报
 */
#include "app.h"
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"
#include "bsp_key.h"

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

/* 七色灯任务：等 K1 按下开灯，500ms 循环变色，再按 K1 关灯 */
static void vLedTask(void *pv)
{
    uint8_t color;

    for (;;)
    {
        /* 阻塞等待 K1 按下 */
        if (xSemaphoreTake(s_k1_sem, portMAX_DELAY) == pdTRUE)
        {
            color = 0;
            BSP_LED_ShowIndex(0);

            for (;;)
            {
                /* 等 500ms；期间再按 K1 则关灯退出 */
                if (xSemaphoreTake(s_k1_sem, pdMS_TO_TICKS(500)) == pdTRUE)
                {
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

/* 初始化外设、创建信号量与任务 */
void App_Init(void)
{
    BSP_LED_Init();
    BSP_Beep_Init();
    BSP_USART_Init();
    DHT11_Init();

    s_k1_sem = xSemaphoreCreateBinary();
    s_k2_sem = xSemaphoreCreateBinary();
    BSP_Key_Init(s_k1_sem, s_k2_sem);

    xTaskCreate(vLedTask, "led",   configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    xTaskCreate(vBeepTask, "beep", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    xTaskCreate(vDht11Task, "dht", configMINIMAL_STACK_SIZE * 3, NULL, 1, NULL);

    BSP_USART_SendString("FreeRTOS: K1=LED K2=beep\r\n");
}
