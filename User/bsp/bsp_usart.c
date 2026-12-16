/**
 * @file    bsp_usart.c
 * @brief   USART1 串口驱动（轮询发送，用于向上位机上报 DHT11 数据）
 */
#include "bsp_usart.h"

/* 初始化 USART1：PA9(TX)/PA10(RX)，115200 8N1 */
void BSP_USART_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    /* PA9 复用推挽输出 -> TX */
    gpio.GPIO_Pin = GPIO_Pin_9;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    /* PA10 浮空输入 -> RX */
    gpio.GPIO_Pin = GPIO_Pin_10;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    usart.USART_BaudRate = 115200;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &usart);

    USART_Cmd(USART1, ENABLE);
}

/* 发送一个字节（阻塞等待发送完成） */
void BSP_USART_SendByte(uint8_t data)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(USART1, data);
}

/* 发送字符串 */
void BSP_USART_SendString(const char *str)
{
    while (*str != '\0')
    {
        BSP_USART_SendByte((uint8_t)*str);
        str++;
    }
}
