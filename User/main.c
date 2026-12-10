/**
  ******************************************************************************
  * @file    main.c
  * @brief   K1(PA0) toggles the 7-colour LED, K2(PC13) toggles the SOS buzzer.
  *
  * Hardware:
  *   LED  : PB5 -> red, PB0 -> green, PB1 -> blue, common anode, active low.
  *   KEY1 : PA0, active high (external 4.7k pull-down, switch to 3.3V).
  *   KEY2 : PC13, active high.
  *   BEEP : PA8, high = sound (same convention as Demo_Code/fengmingqi).
  ******************************************************************************
  */

#include "stm32f10x.h"

#define LED_R_PIN        GPIO_Pin_5
#define LED_G_PIN        GPIO_Pin_0
#define LED_B_PIN        GPIO_Pin_1
#define LED_ALL_PINS     (LED_R_PIN | LED_G_PIN | LED_B_PIN)

#define KEY1_PORT        GPIOA
#define KEY1_PIN         GPIO_Pin_0
#define KEY2_PORT        GPIOC
#define KEY2_PIN         GPIO_Pin_13

#define BEEP_PORT        GPIOA
#define BEEP_PIN         GPIO_Pin_8
#define BEEP_ON()        GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()       GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

#define KEY_SCAN_MS      10U
#define KEY_DEBOUNCE     3U
#define LED_STEP_MS      1000U
#define COLOR_COUNT      7U
#define SOS_COUNT        18U

typedef struct
{
    uint8_t on;
    uint16_t ms;
} SosStep;

typedef struct
{
    uint8_t raw;
    uint8_t stable;
    uint8_t count;
} KeyState;

static volatile uint32_t g_ms;

static uint8_t  g_led_on;
static uint32_t g_led_index;
static uint32_t g_led_last_ms;

static uint8_t  g_beep_on;
static uint32_t g_sos_index;
static uint32_t g_sos_last_ms;

static KeyState g_key1;
static KeyState g_key2;

static const uint16_t g_colors[COLOR_COUNT] =
{
    LED_R_PIN,
    LED_G_PIN,
    LED_B_PIN,
    LED_R_PIN | LED_G_PIN,
    LED_R_PIN | LED_B_PIN,
    LED_G_PIN | LED_B_PIN,
    LED_ALL_PINS
};

/* dot=200ms, dash=600ms, symbol gap=200ms, letter gap=600ms, repeat gap=1400ms */
static const SosStep g_sos[SOS_COUNT] =
{
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 600},
    {1, 600}, {0, 200}, {1, 600}, {0, 200}, {1, 600}, {0, 600},
    {1, 200}, {0, 200}, {1, 200}, {0, 200}, {1, 200}, {0, 1400}
};

static void LED_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_SetBits(GPIOB, LED_ALL_PINS);

    gpio.GPIO_Pin = LED_ALL_PINS;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);
}

static void LED_Show(uint16_t on)
{
    uint32_t on_bits = (uint32_t)on & LED_ALL_PINS;
    GPIOB->BSRR = (on_bits << 16) | ((uint32_t)LED_ALL_PINS & ~on_bits);
}

static void LED_Off(void)
{
    GPIO_SetBits(GPIOB, LED_ALL_PINS);
}

static void Key_Init(void)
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

static void BEEP_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    BEEP_OFF();

    gpio.GPIO_Pin = BEEP_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(BEEP_PORT, &gpio);

    BEEP_OFF();
}

static void LED_Task(void)
{
    if (!g_led_on)
    {
        return;
    }

    if ((g_ms - g_led_last_ms) >= LED_STEP_MS)
    {
        g_led_last_ms = g_ms;
        g_led_index++;
        if (g_led_index >= COLOR_COUNT)
        {
            g_led_index = 0;
        }
        LED_Show(g_colors[g_led_index]);
    }
}

static void BEEP_Task(void)
{
    if (!g_beep_on)
    {
        return;
    }

    if ((g_ms - g_sos_last_ms) >= g_sos[g_sos_index].ms)
    {
        g_sos_last_ms = g_ms;
        g_sos_index++;
        if (g_sos_index >= SOS_COUNT)
        {
            g_sos_index = 0;
        }

        if (g_sos[g_sos_index].on)
        {
            BEEP_ON();
        }
        else
        {
            BEEP_OFF();
        }
    }
}

static void Key1_OnPress(void)
{
    g_led_on = !g_led_on;

    if (g_led_on)
    {
        g_led_index = 0;
        g_led_last_ms = g_ms;
        LED_Show(g_colors[0]);
    }
    else
    {
        LED_Off();
    }
}

static void Key2_OnPress(void)
{
    g_beep_on = !g_beep_on;

    if (g_beep_on)
    {
        g_sos_index = 0;
        g_sos_last_ms = g_ms;
        BEEP_ON();
    }
    else
    {
        BEEP_OFF();
    }
}

static void Key_Update(KeyState *key, uint8_t raw, void (*on_press)(void))
{
    if (raw != key->raw)
    {
        key->raw = raw;
        key->count = 0;
        return;
    }

    if (key->count < KEY_DEBOUNCE)
    {
        key->count++;
        if ((key->count == KEY_DEBOUNCE) && (raw != key->stable))
        {
            key->stable = raw;
            if (raw)
            {
                on_press();
            }
        }
    }
}

static void Key_Scan(void)
{
    static uint32_t last_ms;
    uint8_t k1;
    uint8_t k2;

    if ((g_ms - last_ms) < KEY_SCAN_MS)
    {
        return;
    }
    last_ms = g_ms;

    k1 = GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) ? 1 : 0;
    k2 = GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) ? 1 : 0;

    Key_Update(&g_key1, k1, Key1_OnPress);
    Key_Update(&g_key2, k2, Key2_OnPress);
}

static void Time_Init(void)
{
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / 1000U);
}

void SysTick_Handler(void)
{
    g_ms++;
}

int main(void)
{
    LED_Init();
    Key_Init();
    BEEP_Init();
    Time_Init();

    while (1)
    {
        Key_Scan();
        LED_Task();
        BEEP_Task();
    }
}
