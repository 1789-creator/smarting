/* 按键（EXTI 中断）接口 */
#ifndef __BSP_KEY_H
#define __BSP_KEY_H

#include "stm32f10x.h"

typedef void (*BSP_Key_Callback)(void);

void BSP_Key_Init(void);
void BSP_Key_SetCallback1(BSP_Key_Callback cb);
void BSP_Key_SetCallback2(BSP_Key_Callback cb);

#endif
