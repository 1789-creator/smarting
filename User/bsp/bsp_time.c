/**
 * @file    bsp_time.c
 * @brief   1ms SysTick 时基 + 毫秒延时
 */
#include "bsp_time.h"

/* 系统上电后的毫秒计数器，由 SysTick_Handler 累加 */
static volatile uint32_t g_ms;

/* 配置 SysTick 为 1ms 并开启中断 */
void BSP_Time_Init(void)
{
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / 1000U);
}

/* SysTick 中断：每 1ms 累加一次 */
void SysTick_Handler(void)
{
    g_ms++;
}

/* 返回当前系统毫秒数 */
uint32_t BSP_Time_GetMs(void)
{
    return g_ms;
}

/* 阻塞式毫秒延时（依赖 SysTick 中断） */
void BSP_DelayMs(uint32_t ms)
{
    uint32_t start = g_ms;
    while ((g_ms - start) < ms)
    {
    }
}
