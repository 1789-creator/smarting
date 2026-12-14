/**
 * @file    main_k1k2.c
 * @brief   程序入口：只负责初始化各模块并进入主循环，不包含具体业务逻辑
 */
#include "app.h"

int main(void)
{
    App_Init();   /* 初始化时间基、LED、蜂鸣器、按键和外部中断 */

    while (1)
    {
        App_Task();   /* 周期执行七色灯任务和 SOS 蜂鸣器任务 */
    }
}
