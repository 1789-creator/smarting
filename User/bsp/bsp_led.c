/**
 * @file    bsp_led.c
 * @brief   七色 RGB 灯驱动，控制 PB5/PB0/PB1
 */
#include "bsp_led.h"

/* RGB 灯引脚：共阳极，低电平点亮 */
#define LED_R_PIN      GPIO_Pin_5   /* 红 */
#define LED_G_PIN      GPIO_Pin_0   /* 绿 */
#define LED_B_PIN      GPIO_Pin_1   /* 蓝 */
#define LED_ALL_PINS   (LED_R_PIN | LED_G_PIN | LED_B_PIN)

/* 七种颜色：红、绿、蓝、黄、紫、青、白 */
static const uint16_t s_colors[BSP_LED_COLOR_COUNT] =
{
    LED_R_PIN,
    LED_G_PIN,
    LED_B_PIN,
    LED_R_PIN | LED_G_PIN,
    LED_R_PIN | LED_B_PIN,
    LED_G_PIN | LED_B_PIN,
    LED_ALL_PINS
};

/* 写 BSRR 一次同时更新三路颜色，避免中间闪烁 */
static void LED_Show(uint16_t on)
{
    uint32_t on_bits = (uint32_t)on & LED_ALL_PINS;
    GPIOB->BSRR = (on_bits << 16) | ((uint32_t)LED_ALL_PINS & ~on_bits);
}

/* 初始化 PB5/PB0/PB1 为推挽输出，上电默认全灭 */
void BSP_LED_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_SetBits(GPIOB, LED_ALL_PINS);

    gpio.GPIO_Pin = LED_ALL_PINS;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);
}

/* 显示第 index 种颜色 */
void BSP_LED_ShowIndex(uint8_t index)
{
    LED_Show(s_colors[index % BSP_LED_COLOR_COUNT]);
}

/* 关闭所有颜色 */
void BSP_LED_Off(void)
{
    GPIO_SetBits(GPIOB, LED_ALL_PINS);
}
