/**
 * @file    bsp_touch.h
 * @brief   XPT2046 电阻触摸屏（触摸用于切换 LCD 页面）
 *
 * 野火指南者/霸道 3.2 寸屏触摸引脚（与原理图 LCD_TP 5 根线对应）：
 *   PD13 = CS#，PE0 = DCLK，PE2 = DIN(MOSI)，PE3 = DOUT(MISO)，PE4 = PENIRQ
 */
#ifndef __BSP_TOUCH_H
#define __BSP_TOUCH_H

#include "stm32f10x.h"

void    BSP_Touch_Init(void);
uint8_t BSP_Touch_IsPressed(void);

#endif /* __BSP_TOUCH_H */
