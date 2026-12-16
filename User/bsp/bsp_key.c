/**
 * @file    bsp_key.c
 * @brief   按键驱动，使用 EXTI 外部中断，内部做 30ms 消抖
 *
 * K1 接 PA0，K2 接 PC13，均为高电平按下（外部下拉，按下接 3.3V）
 */
#include "bsp_key.h"
#include "bsp_time.h"

#define KEY1_PORT        GPIOA
#define KEY1_PIN         GPIO_Pin_0
#define KEY2_PORT        GPIOC
#define KEY2_PIN         GPIO_Pin_13

/* 按键消抖时间 */
#define KEY_DEBOUNCE_MS  30U

/* 两个按键按下后要执行的回调函数 */
static BSP_Key_Callback s_key1_cb;
static BSP_Key_Callback s_key2_cb;

/* 两个按键上一次有效按下的时间，用于消抖 */
static volatile uint32_t s_key1_last_ms;
static volatile uint32_t s_key2_last_ms;

/* 把 PA0、PC13 配置为下拉输入 */
static void Key_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC, ENABLE);

    gpio.GPIO_Pin = KEY1_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPD;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(KEY1_PORT, &gpio);

    gpio.GPIO_Pin = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &gpio);
}

/* 配置 EXTI 外部中断：上升沿触发，并使能 NVIC */
static void Key_EXTI_Init(void)
{
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);

    /* 把 PA0 映射到 EXTI0，把 PC13 映射到 EXTI13 */
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOC, GPIO_PinSource13);

    /* 上升沿触发，清除旧挂起标志，使能中断 */
    EXTI->RTSR |= (EXTI_Line0 | EXTI_Line13);
    EXTI->FTSR &= ~(EXTI_Line0 | EXTI_Line13);
    EXTI->PR = (EXTI_Line0 | EXTI_Line13);
    EXTI->IMR |= (EXTI_Line0 | EXTI_Line13);

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    /* 使能 K1 的 EXTI0 中断 */
    nvic.NVIC_IRQChannel = EXTI0_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 0;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    /* 使能 K2 的 EXTI13 中断（属于 EXTI15_10） */
    nvic.NVIC_IRQChannel = EXTI15_10_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 0;
    nvic.NVIC_IRQChannelSubPriority = 1;
    NVIC_Init(&nvic);
}

/* 初始化按键 GPIO 和外部中断 */
void BSP_Key_Init(void)
{
    Key_GPIO_Init();
    Key_EXTI_Init();

    /* 初始化消抖时间，保证第一次按下也能正常响应 */
    s_key1_last_ms = BSP_Time_GetMs() - KEY_DEBOUNCE_MS;
    s_key2_last_ms = BSP_Time_GetMs() - KEY_DEBOUNCE_MS;
}

/* 注册 K1 按下回调 */
void BSP_Key_SetCallback1(BSP_Key_Callback cb)
{
    s_key1_cb = cb;
}

/* 注册 K2 按下回调 */
void BSP_Key_SetCallback2(BSP_Key_Callback cb)
{
    s_key2_cb = cb;
}

/* K1（PA0）外部中断：清除标志、消抖、调用回调 */
void EXTI0_IRQHandler(void)
{
    if (EXTI->PR & EXTI_Line0)
    {
        EXTI->PR = EXTI_Line0;   /* 写 1 清除挂起标志 */

        if ((BSP_Time_GetMs() - s_key1_last_ms) >= KEY_DEBOUNCE_MS)
        {
            s_key1_last_ms = BSP_Time_GetMs();
            if (s_key1_cb)
            {
                s_key1_cb();
            }
        }
    }
}

/* K2（PC13）外部中断：清除标志、消抖、调用回调 */
void EXTI15_10_IRQHandler(void)
{
    if (EXTI->PR & EXTI_Line13)
    {
        EXTI->PR = EXTI_Line13;   /* 写 1 清除挂起标志 */

        if ((BSP_Time_GetMs() - s_key2_last_ms) >= KEY_DEBOUNCE_MS)
        {
            s_key2_last_ms = BSP_Time_GetMs();
            if (s_key2_cb)
            {
                s_key2_cb();
            }
        }
    }
}
