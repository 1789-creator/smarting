/**
 * @file    bsp_key.c
 * @brief   按键驱动：EXTI 外部中断 + FreeRTOS 信号量通知
 *
 * K1 接 PA0，K2 接 PC13，均为高电平按下（外部下拉，按下接 3.3V）。
 * 中断里做 30ms 消抖，然后释放信号量给任务。
 */
#include "bsp_key.h"
#include "task.h"

#define KEY1_PORT        GPIOA
#define KEY1_PIN         GPIO_Pin_0
#define KEY2_PORT        GPIOC
#define KEY2_PIN         GPIO_Pin_13

#define KEY_DEBOUNCE_MS  30U

static SemaphoreHandle_t s_k1_sem;
static SemaphoreHandle_t s_k2_sem;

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

/* 配置 EXTI：上升沿触发；中断优先级必须 >= configMAX_SYSCALL_INTERRUPT_PRIORITY(5) */
static void Key_EXTI_Init(void)
{
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOC, GPIO_PinSource13);

    EXTI->RTSR |= (EXTI_Line0 | EXTI_Line13);
    EXTI->FTSR &= ~(EXTI_Line0 | EXTI_Line13);
    EXTI->PR = (EXTI_Line0 | EXTI_Line13);
    EXTI->IMR |= (EXTI_Line0 | EXTI_Line13);

    nvic.NVIC_IRQChannel = EXTI0_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 6;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    nvic.NVIC_IRQChannel = EXTI15_10_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 6;
    nvic.NVIC_IRQChannelSubPriority = 1;
    NVIC_Init(&nvic);
}

void BSP_Key_Init(SemaphoreHandle_t k1_sem, SemaphoreHandle_t k2_sem)
{
    s_k1_sem = k1_sem;
    s_k2_sem = k2_sem;

    Key_GPIO_Init();
    Key_EXTI_Init();
}

/* K1（PA0）外部中断 */
void EXTI0_IRQHandler(void)
{
    static volatile uint32_t last_ms;
    BaseType_t xWoken = pdFALSE;

    if (EXTI->PR & EXTI_Line0)
    {
        EXTI->PR = EXTI_Line0;

        uint32_t now = xTaskGetTickCountFromISR();
        if ((now - last_ms) >= pdMS_TO_TICKS(KEY_DEBOUNCE_MS))
        {
            last_ms = now;
            if (s_k1_sem)
            {
                xSemaphoreGiveFromISR(s_k1_sem, &xWoken);
            }
        }
    }

    portYIELD_FROM_ISR(xWoken);
}

/* K2（PC13）外部中断（属于 EXTI15_10） */
void EXTI15_10_IRQHandler(void)
{
    static volatile uint32_t last_ms;
    BaseType_t xWoken = pdFALSE;

    if (EXTI->PR & EXTI_Line13)
    {
        EXTI->PR = EXTI_Line13;

        uint32_t now = xTaskGetTickCountFromISR();
        if ((now - last_ms) >= pdMS_TO_TICKS(KEY_DEBOUNCE_MS))
        {
            last_ms = now;
            if (s_k2_sem)
            {
                xSemaphoreGiveFromISR(s_k2_sem, &xWoken);
            }
        }
    }

    portYIELD_FROM_ISR(xWoken);
}
