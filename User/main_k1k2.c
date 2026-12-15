/**
 * @file    main_k1k2.c
 * @brief   程序入口：只负责初始化各模块并进入主循环
 */
#include "app.h"

int main(void)
{
    App_Init();   /* 初始化时基、LED、蜂鸣器和串口 */

    while (1)
    {
        App_Task();   /* 周期执行流水灯任务和蜂鸣器任务 */
    }
}
