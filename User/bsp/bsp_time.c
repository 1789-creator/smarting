/**
 * @file    bsp_time.c
 * @brief   1 ms SysTick 时基，轮询计数，不使能 SysTick 中断
 */
#include "bsp_time.h"

/* 系统上电后的毫秒计数器，由 BSP_Time_Poll() 更新 */
static volatile uint32_t g_ms;

/* 配置 SysTick 为 1 ms 自由运行计数器，但不开启中断 */
void BSP_Time_Init(void)
{
    SystemCoreClockUpdate();
    SysTick->LOAD = (SystemCoreClock / 1000U) - 1U;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

/* 在主循环中调用，检测 1 ms 溢出并累加计数 */
void BSP_Time_Poll(void)
{
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk)
    {
        g_ms++;
    }
}

/* 返回当前系统毫秒数 */
uint32_t BSP_Time_GetMs(void)
{
    return g_ms;
}
