/**
 * @file    main.c
 * @brief   FreeRTOS 入口：初始化外设并启动调度器
 */
#include "stm32f10x.h"
#include "app.h"
#include "FreeRTOS.h"
#include "task.h"

int main(void)
{
    /* FreeRTOS 要求 4 位全部作为抢占优先级（Group 4） */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    App_Init();              /* 初始化外设、信号量并创建任务 */

    vTaskStartScheduler();   /* 启动调度器，不再返回 */

    while (1)
    {
    }
}
