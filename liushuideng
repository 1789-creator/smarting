#include "stm32f10x.h"

#define LED_R_PIN   (1U << 5)
#define LED_G_PIN   (1U << 0)
#define LED_B_PIN   (1U << 1)
#define LED_ALL_PIN (LED_R_PIN | LED_G_PIN | LED_B_PIN)

static void LED_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    GPIOB->BSRR = LED_ALL_PIN;

    GPIOB->CRL &= ~(GPIO_CRL_MODE0 | GPIO_CRL_CNF0 |
                    GPIO_CRL_MODE1 | GPIO_CRL_CNF1 |
                    GPIO_CRL_MODE5 | GPIO_CRL_CNF5);
    GPIOB->CRL |= (GPIO_CRL_MODE0_1 | GPIO_CRL_MODE1_1 | GPIO_CRL_MODE5_1);
}

static void LED_Show(uint16_t on)
{
    uint32_t on_bits = (uint32_t)on & LED_ALL_PIN;
    GPIOB->BSRR = (on_bits << 16) | (LED_ALL_PIN & ~on_bits);
}

static void Delay_Init(void)
{
    SystemCoreClockUpdate();
    SysTick->LOAD = SystemCoreClock / 1000U - 1U;
    SysTick->VAL = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

static void Delay_ms(uint32_t ms)
{
    while (ms-- != 0U)
    {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U)
        {
        }
    }
}

int main(void)
{
    static const uint16_t colors[] =
    {
        LED_R_PIN,
        LED_G_PIN,
        LED_B_PIN,
        LED_R_PIN | LED_G_PIN,
        LED_R_PIN | LED_B_PIN,
        LED_G_PIN | LED_B_PIN,
        LED_ALL_PIN
    };
    uint32_t i;

    LED_Init();
    Delay_Init();

    while (1)
    {
        for (i = 0U; i < sizeof(colors) / sizeof(colors[0]); i++)
        {
            LED_Show(colors[i]);
            Delay_ms(1000U);
        }
    }
}