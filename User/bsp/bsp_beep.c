/**
 * @file    bsp_beep.c
 * @brief   蜂鸣器驱动，控制 PA8
 */
#include "bsp_beep.h"

/* 蜂鸣器引脚：PA8，高电平响 */
#define BEEP_PORT   GPIOA
#define BEEP_PIN    GPIO_Pin_8

/* 初始化 PA8 为推挽输出，上电默认关闭 */
void BSP_Beep_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    BSP_Beep_Off();

    gpio.GPIO_Pin = BEEP_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(BEEP_PORT, &gpio);

    BSP_Beep_Off();
}

/* 打开蜂鸣器 */
void BSP_Beep_On(void)
{
    GPIO_SetBits(BEEP_PORT, BEEP_PIN);
}

/* 关闭蜂鸣器 */
void BSP_Beep_Off(void)
{
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
}
