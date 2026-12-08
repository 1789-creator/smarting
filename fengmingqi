#include "stm32f10x.h"

static void delay_ms(uint32_t ms)
{
    SysTick->LOAD = SystemCoreClock / 1000 - 1;
    SysTick->VAL = 0;
    SysTick->CTRL = 5;

    while (ms--)
    {
        while ((SysTick->CTRL & 0x10000) == 0);
    }

    SysTick->CTRL = 0;
}

static void beep(uint16_t ms)
{
    GPIO_SetBits(GPIOA, GPIO_Pin_8);
    delay_ms(ms);
    GPIO_ResetBits(GPIOA, GPIO_Pin_8);
    delay_ms(200);
}

int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    uint8_t i;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    while (1)
    {
        for (i = 0; i < 3; i++) beep(200);
        delay_ms(400);

        for (i = 0; i < 3; i++) beep(600);
        delay_ms(400);

        for (i = 0; i < 3; i++) beep(200);
        delay_ms(1200);
    }
}