/* SysTick 1 ms 时基接口 */
#ifndef __BSP_TIME_H
#define __BSP_TIME_H

#include "stm32f10x.h"

void     BSP_Time_Init(void);
uint32_t BSP_Time_GetMs(void);

#endif
