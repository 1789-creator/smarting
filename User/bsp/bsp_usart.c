/**
 * @file    bsp_usart.c
 * @brief   USART1 串口驱动（轮询发送 + 中断接收）
 *
 * 发送：向上位机上报 DHT11 数据、时间校时应答。
 * 接收：电脑通过串口发送 ASCII 校时命令，如
 *       TIME=2026-12-21 09:30:00\n
 *       中断只负责把字节放进环形缓冲区，命令解析在 vTimeSyncTask 中完成。
 */
#include "bsp_usart.h"

#define BSP_USART_RX_BUF_SIZE   128U

static volatile uint8_t  s_rx_buf[BSP_USART_RX_BUF_SIZE];
static volatile uint16_t s_rx_head = 0U;
static volatile uint16_t s_rx_tail = 0U;

/* 初始化 USART1：PA9(TX)/PA10(RX)，115200 8N1 */
void BSP_USART_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;
    NVIC_InitTypeDef nvic;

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

    /* 接收中断：只把字节存入环形缓冲区，不调用任何 FreeRTOS API */
    s_rx_head = 0U;
    s_rx_tail = 0U;
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

    nvic.NVIC_IRQChannel = USART1_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 6;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}

/* 发送一个字节（阻塞等待发送完成） */
void BSP_USART_SendByte(uint8_t data)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(USART1, data);
}

/* 发送字符串（关中断保护整帧，避免 DHT11 上报与校时应答交叉） */
void BSP_USART_SendString(const char *str)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    while (*str != '\0')
    {
        BSP_USART_SendByte((uint8_t)*str);
        str++;
    }
    __set_PRIMASK(primask);
}

/* 从环形缓冲区读取一个字节；缓冲区为空时返回 -1 */
int BSP_USART_ReadByte(void)
{
    uint8_t ch;

    if (s_rx_head == s_rx_tail)
    {
        return -1;
    }

    ch = s_rx_buf[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1U) % BSP_USART_RX_BUF_SIZE);
    return (int)ch;
}

void USART1_IRQHandler(void)
{
    uint8_t ch;
    uint16_t next;

    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        ch = (uint8_t)USART_ReceiveData(USART1);   /* 读 DR 同时清除 RXNE */
        next = (uint16_t)((s_rx_head + 1U) % BSP_USART_RX_BUF_SIZE);
        if (next != s_rx_tail)
        {
            s_rx_buf[s_rx_head] = ch;
            s_rx_head = next;
        }
        /* 缓冲区满则丢弃新字节，不覆盖尚未读取的数据 */
    }

    if (USART_GetFlagStatus(USART1, USART_FLAG_ORE) != RESET)
    {
        (void)USART_ReceiveData(USART1);            /* 读 DR 清除溢出标志 */
    }
}
