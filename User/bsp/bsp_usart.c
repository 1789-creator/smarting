/**
 * @file    bsp_usart.c
 * @brief   USART1 串口驱动：接收上位机单字节命令
 */
#include "bsp_usart.h"

#define USART1_PORT     GPIOA
#define USART1_TX_PIN   GPIO_Pin_9
#define USART1_RX_PIN   GPIO_Pin_10

/* 收到命令字节后的回调 */
static BSP_USART_CmdCallback s_cb;

/* 初始化 USART1 和接收中断 */
void BSP_USART_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    /* PA9 复用推挽输出作为 TX */
    gpio.GPIO_Pin = USART1_TX_PIN;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(USART1_PORT, &gpio);

    /* PA10 浮空输入作为 RX */
    gpio.GPIO_Pin = USART1_RX_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(USART1_PORT, &gpio);

    usart.USART_BaudRate = 115200;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &usart);

    /* 使能 RXNE 接收中断 */
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

    nvic.NVIC_IRQChannel = USART1_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    USART_Cmd(USART1, ENABLE);
}

/* 发送一个字节 */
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

/* 注册命令回调 */
void BSP_USART_SetCmdCallback(BSP_USART_CmdCallback cb)
{
    s_cb = cb;
}

/* 接收中断：每收到一个字节就交给回调处理 */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        uint8_t ch = (uint8_t)USART_ReceiveData(USART1);
        if (s_cb)
        {
            s_cb(ch);
        }
    }
}
