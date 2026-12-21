/* USART1 串口接口（发送 + 中断接收） */
#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"

void BSP_USART_Init(void);
void BSP_USART_SendByte(uint8_t data);
void BSP_USART_SendString(const char *str);
int  BSP_USART_ReadByte(void);   /* 读到一个字节返回 0..255，没有数据返回 -1 */

#endif
