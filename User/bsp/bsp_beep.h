/* 蜂鸣器接口 */
#ifndef __BSP_BEEP_H
#define __BSP_BEEP_H

#include "stm32f10x.h"

void BSP_Beep_Init(void);
void BSP_Beep_On(void);
void BSP_Beep_Off(void);

#endif
