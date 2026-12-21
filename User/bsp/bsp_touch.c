/**
 * @file    bsp_touch.c
 * @brief   XPT2046 电阻触摸屏引脚初始化与触摸检测
 *
 * 本工程只需要“是否正在触摸”来切换页面，不需要坐标，
 * 因此直接读 PENIRQ 引脚电平：手指按下时 XPT2046 把 PENIRQ 拉低，松开后恢复高电平。
 * 引脚定义来自野火指南者原理图（LCD_TP 5 根线）：
 *   CS# = PD13, DCLK = PE0, DIN = PE2, DOUT = PE3, PENIRQ = PE4
 */
#include "bsp_touch.h"

#define TOUCH_CS_PORT     GPIOD
#define TOUCH_CS_PIN      GPIO_Pin_13

#define TOUCH_CLK_PORT    GPIOE
#define TOUCH_CLK_PIN     GPIO_Pin_0

#define TOUCH_MOSI_PORT   GPIOE
#define TOUCH_MOSI_PIN    GPIO_Pin_2

#define TOUCH_MISO_PORT   GPIOE
#define TOUCH_MISO_PIN    GPIO_Pin_3

#define TOUCH_IRQ_PORT    GPIOE
#define TOUCH_IRQ_PIN     GPIO_Pin_4

void BSP_Touch_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    /* DCLK、DIN、CS# 为推挽输出 */
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;

    gpio.GPIO_Pin = TOUCH_CLK_PIN;
    GPIO_Init(TOUCH_CLK_PORT, &gpio);

    gpio.GPIO_Pin = TOUCH_MOSI_PIN;
    GPIO_Init(TOUCH_MOSI_PORT, &gpio);

    gpio.GPIO_Pin = TOUCH_CS_PIN;
    GPIO_Init(TOUCH_CS_PORT, &gpio);

    /* DOUT 与 PENIRQ 为上拉输入 */
    gpio.GPIO_Mode = GPIO_Mode_IPU;

    gpio.GPIO_Pin = TOUCH_MISO_PIN;
    GPIO_Init(TOUCH_MISO_PORT, &gpio);

    gpio.GPIO_Pin = TOUCH_IRQ_PIN;
    GPIO_Init(TOUCH_IRQ_PORT, &gpio);

    /* 总线空闲状态：CLK、DIN 低电平；CS# 拉低选中 XPT2046（同野火官方驱动） */
    GPIO_ResetBits(TOUCH_CLK_PORT, TOUCH_CLK_PIN);
    GPIO_ResetBits(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN);
    GPIO_ResetBits(TOUCH_CS_PORT, TOUCH_CS_PIN);
}

/* 返回 1 表示正在触摸（PENIRQ 低电平有效），0 表示未触摸 */
uint8_t BSP_Touch_IsPressed(void)
{
    return (GPIO_ReadInputDataBit(TOUCH_IRQ_PORT, TOUCH_IRQ_PIN) == Bit_RESET) ? 1U : 0U;
}
