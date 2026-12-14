/* USART1 串口接口 */
#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"

void BSP_USART_Init(void);
void BSP_USART_SendByte(uint8_t data);
void BSP_USART_SendString(const char *str);
void BSP_USART_EchoTask(void);

#endif
