/* USART1 串口接口：接收上位机单字节命令 */
#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"

typedef void (*BSP_USART_CmdCallback)(uint8_t ch);

void BSP_USART_Init(void);
void BSP_USART_SendByte(uint8_t data);
void BSP_USART_SendString(const char *str);
void BSP_USART_SetCmdCallback(BSP_USART_CmdCallback cb);

#endif
