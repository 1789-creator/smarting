/**
 * @file    bsp_usart.c
 * @brief   USART1 串口驱动：回显最后一个字符
 */
#include "bsp_usart.h"
#include "bsp_time.h"

#define USART1_PORT     GPIOA
#define USART1_TX_PIN   GPIO_Pin_9
#define USART1_RX_PIN   GPIO_Pin_10

/* 判断是单字符还是多字符输入的时间窗口 */
#define RX_GROUP_TIMEOUT_MS  20U

/* 本次收到的最后一个字符、字符个数、第一个字符到达时间 */
static volatile uint8_t  s_rx_last;
static volatile uint8_t  s_rx_count;
static volatile uint32_t s_rx_start_ms;

/* 初始化 USART1 和接收中断 */
void BSP_USART_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    /* PA9 复用推挽输出，作为 TX */
    gpio.GPIO_Pin = USART1_TX_PIN;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(USART1_PORT, &gpio);

    /* PA10 浮空输入，作为 RX */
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

/* 发送一个字节：先等发送寄存器空，再写入 */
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

/* 接收中断：只记录字符，不立刻回显，由 EchoTask 回显最后一个字符 */
void USART1_IRQHandler(void)
{
    uint8_t ch;

    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        ch = (uint8_t)USART_ReceiveData(USART1);

        if (s_rx_count == 0)
        {
            s_rx_start_ms = BSP_Time_GetMs();
        }
        s_rx_last = ch;   /* 始终记录最后一个字符 */
        s_rx_count++;
    }
}

/* 主循环调用：窗口结束后回显最后收到的那个字符 */
void BSP_USART_EchoTask(void)
{
    if (s_rx_count == 0)
    {
        return;
    }

    if ((BSP_Time_GetMs() - s_rx_start_ms) >= RX_GROUP_TIMEOUT_MS)
    {
        BSP_USART_SendByte(s_rx_last);   /* 只回显最后一个字符 */
        s_rx_count = 0;
    }
}
