/**
 * @file    bsp_time.c
 * @brief   1 ms SysTick 时基，为整个工程提供毫秒计时
 */
#include "bsp_time.h"

/* 系统上电后的毫秒计数器，在 SysTick 中断里自增 */
static volatile uint32_t g_ms;

/* 初始化 SysTick，使其每 1 ms 产生一次中断 */
void BSP_Time_Init(void)
{
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / 1000U);
}

/* 返回当前系统毫秒数 */
uint32_t BSP_Time_GetMs(void)
{
    return g_ms;
}

/* SysTick 中断服务函数：每 1 ms 加 1 */
void SysTick_Handler(void)
{
    g_ms++;
}
