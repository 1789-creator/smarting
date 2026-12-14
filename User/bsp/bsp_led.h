/* 七色 RGB 灯接口 */
#ifndef __BSP_LED_H
#define __BSP_LED_H

#include "stm32f10x.h"

#define BSP_LED_COLOR_COUNT  7U

void BSP_LED_Init(void);
void BSP_LED_ShowIndex(uint8_t index);
void BSP_LED_Off(void);

#endif
