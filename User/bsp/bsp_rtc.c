/**
 * @file    bsp_rtc.c
 * @brief   STM32F103 内部 RTC 驱动
 *
 * 首次上电（备份域无标记）时初始化 RTC：
 *   1. 优先使用外部 32.768kHz 晶振（LSE），设定预分频 32767（1s 计数）；
 *   2. LSE 起振失败则回退到内部 LSI（约 40kHz），预分频 39999。
 * 计数器从 2026-01-01 00:00:00 开始，由 BSP_RTC_GetDateTime 换算成日期时间。
 */
#include "bsp_rtc.h"

#define RTC_BKP_MAGIC   0xA5A5U

static uint8_t RTC_IsLeapYear(uint16_t year)
{
    return (uint8_t)(((year % 4U == 0U) && (year % 100U != 0U)) || (year % 400U == 0U));
}

static uint8_t RTC_DaysInMonth(uint16_t year, uint8_t month)
{
    static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if ((month == 2U) && RTC_IsLeapYear(year))
    {
        return 29U;
    }
    return days[month - 1U];
}

void BSP_RTC_Init(void)
{
    uint32_t timeout;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    if (BKP_ReadBackupRegister(BKP_DR1) != RTC_BKP_MAGIC)
    {
        /* 尝试 LSE */
        RCC_LSEConfig(RCC_LSE_ON);
        timeout = 0x0FFFFFU;
        while ((RCC_GetFlagStatus(RCC_FLAG_LSERDY) == RESET) && (timeout-- != 0U))
        {
        }

        if (timeout != 0U)
        {
            RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
            RCC_RTCCLKCmd(ENABLE);
            RTC_WaitForSynchro();
            RTC_WaitForLastTask();
            RTC_SetPrescaler(32767U);     /* LSE 32768Hz -> 1Hz */
            RTC_WaitForLastTask();
        }
        else
        {
            /* LSE 起振失败，改用 LSI */
            RCC_LSICmd(ENABLE);
            timeout = 0x0FFFFFU;
            while ((RCC_GetFlagStatus(RCC_FLAG_LSIRDY) == RESET) && (timeout-- != 0U))
            {
            }
            RCC_RTCCLKConfig(RCC_RTCCLKSource_LSI);
            RCC_RTCCLKCmd(ENABLE);
            RTC_WaitForSynchro();
            RTC_WaitForLastTask();
            RTC_SetPrescaler(39999U);     /* LSI 约 40kHz -> 1Hz */
            RTC_WaitForLastTask();
        }

        /* 设定起始时间：2026-01-01 00:00:00 */
        RTC_SetCounter(0U);
        RTC_WaitForLastTask();
        BKP_WriteBackupRegister(BKP_DR1, RTC_BKP_MAGIC);
    }
    else
    {
        /* 备份域已有时间，只需确保 RTC 时钟开启 */
        RCC_RTCCLKCmd(ENABLE);
        RTC_WaitForSynchro();
    }
}

void BSP_RTC_GetDateTime(uint16_t *year, uint8_t *month, uint8_t *day,
                         uint8_t *hour, uint8_t *minute, uint8_t *second)
{
    uint32_t counter = RTC_GetCounter();
    uint32_t days = counter / 86400U;
    uint32_t tod  = counter % 86400U;
    uint16_t y = 2026U;
    uint8_t  m = 1U;

    /* 计算日期（起始日 2026-01-01） */
    while (days >= RTC_DaysInMonth(y, m))
    {
        days -= RTC_DaysInMonth(y, m);
        m++;
        if (m > 12U)
        {
            m = 1U;
            y++;
        }
    }

    *year = y;
    *month = m;
    *day = (uint8_t)(days + 1U);
    *hour = (uint8_t)(tod / 3600U);
    *minute = (uint8_t)((tod / 60U) % 60U);
    *second = (uint8_t)(tod % 60U);
}
