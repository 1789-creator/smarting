/* 按键接口：EXTI 中断 + 信号量通知 */
#ifndef __BSP_KEY_H
#define __BSP_KEY_H

#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "semphr.h"

/* 初始化按键，并注册两个信号量（K1/K2 按下时释放） */
void BSP_Key_Init(SemaphoreHandle_t k1_sem, SemaphoreHandle_t k2_sem);

#endif
