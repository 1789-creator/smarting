/**
 ******************************************************************************
 * @file    bsp_dht11.c
 * @brief   DHT11 单总线温湿度传感器驱动
 *
 * 协议时序：
 *   主机起始：拉低 >= 18ms，再拉高 20~40us 后释放总线
 *   DHT11 响应：低 80us -> 高 80us -> 低 50us（数据起始）
 *   40 位数据：每位 = 低 50us + 高电平，
 *              高电平 26~28us 表示 0，高电平 70us 表示 1
 *
 * 微秒延时使用 TIM2（1MHz 自由运行计数器），精度高且不依赖 SysTick。
 ******************************************************************************
 */
#include "bsp_dht11.h"
#include "bsp_time.h"

/* DHT11 数据线：PE6（可自行修改） */
#define DHT11_PORT    GPIOE
#define DHT11_PIN     GPIO_Pin_6
#define DHT11_RCC     RCC_APB2Periph_GPIOE

#define DHT11_TIMEOUT_US   200U

/* 微秒延时：TIM2 预分频到 1MHz，1 个计数值 = 1us */
static void DelayUs(uint32_t us)
{
    TIM2->CNT = 0;
    while (TIM2->CNT < us)
    {
    }
}

/* 数据线设为推挽输出 */
static void DHT11_SetOutput(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT11_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_PORT, &gpio);
}

/* 数据线设为上拉输入 */
static void DHT11_SetInput(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT11_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(DHT11_PORT, &gpio);
}

/* 等待电平变为 level，超时返回 0 */
static uint8_t DHT11_WaitLevel(uint8_t level, uint32_t timeout_us)
{
    uint32_t t = 0;
    while ((uint8_t)GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) != level)
    {
        DelayUs(1);
        if (++t > timeout_us)
        {
            return 0;
        }
    }
    return 1;
}

/* 读一个位 */
static uint8_t DHT11_ReadBit(void)
{
    uint8_t bit;

    if (!DHT11_WaitLevel(Bit_SET, DHT11_TIMEOUT_US))
    {
        return 0;
    }
    DelayUs(40);   /* 40us 后采样，区分 0/1 */
    bit = (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == Bit_SET) ? 1U : 0U;
    DHT11_WaitLevel(Bit_RESET, DHT11_TIMEOUT_US);
    return bit;
}

/* 读一个字节 */
static uint8_t DHT11_ReadByte(void)
{
    uint8_t i, byte = 0;
    for (i = 0; i < 8; i++)
    {
        byte <<= 1;
        byte |= DHT11_ReadBit();
    }
    return byte;
}

void DHT11_Init(void)
{
    /* 配置 TIM2 为 1MHz 自由运行计数器，用作微秒延时 */
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    SystemCoreClockUpdate();
    TIM2->PSC = (SystemCoreClock / 1000000UL) - 1UL;   /* 1us 计 1 次 */
    TIM2->ARR = 0xFFFF;                                 /* 最大 65535us */
    TIM2->EGR = TIM_EGR_UG;                             /* 立即更新 PSC/ARR */
    TIM2->CR1 = TIM_CR1_CEN;                            /* 启动计数 */

    RCC_APB2PeriphClockCmd(DHT11_RCC, ENABLE);
    DHT11_SetOutput();
    GPIO_SetBits(DHT11_PORT, DHT11_PIN);
}

uint8_t DHT11_Read(uint8_t *hi, uint8_t *hd, uint8_t *ti, uint8_t *td)
{
    uint8_t buf[5];
    uint8_t i;

    /* 1. 主机起始信号：拉低 >= 18ms，再拉高 20~40us */
    DHT11_SetOutput();
    GPIO_ResetBits(DHT11_PORT, DHT11_PIN);
    BSP_DelayMs(20);
    GPIO_SetBits(DHT11_PORT, DHT11_PIN);
    DelayUs(30);

    /* 2. 切换为输入，等待 DHT11 响应 */
    DHT11_SetInput();

    __disable_irq();   /* 关闭中断保证时序 */

    if (!DHT11_WaitLevel(Bit_RESET, DHT11_TIMEOUT_US))
    {
        __enable_irq();
        return DHT11_ERR_NOACK;
    }
    if (!DHT11_WaitLevel(Bit_SET, DHT11_TIMEOUT_US))
    {
        __enable_irq();
        return DHT11_ERR_NOACK;
    }
    if (!DHT11_WaitLevel(Bit_RESET, DHT11_TIMEOUT_US))
    {
        __enable_irq();
        return DHT11_ERR_NOACK;
    }

    /* 3. 读取 40 位数据 */
    for (i = 0; i < 5; i++)
    {
        buf[i] = DHT11_ReadByte();
    }

    __enable_irq();

    /* 4. 校验和 */
    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
    {
        return DHT11_ERR_CHECK;
    }

    *hi = buf[0];
    *hd = buf[1];
    *ti = buf[2];
    *td = buf[3];
    return DHT11_OK;
}
