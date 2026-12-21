/**
 * @file    bsp_rtc.c
 * @brief   STM32F103 内部 RTC 驱动
 *
 * 首次上电（备份域无标记）时初始化 RTC：
 *   1. 优先使用外部 32.768kHz 晶振（LSE），设定预分频 32767（1s 计数）；
 *   2. LSE 起振失败则回退到内部 LSI（约 40kHz），预分频 39999。
 * 初始时间取 Keil 编译时的电脑本地时间（__DATE__ / __TIME__），
 * 运行中可通过串口命令 TIME=YYYY-MM-DD HH:MM:SS 调用 BSP_RTC_SetDateTime
 * 与电脑本地时间精确同步。计数器以 2026-01-01 00:00:00 为零点。
 */
#include "bsp_rtc.h"
#include <string.h>

#define RTC_BKP_MAGIC   0xA5A5U
#define RTC_BKP_BUILD_TAG_XOR   0x5A17C3E1UL

/* 当前 RTC 时钟的预分频值，校时后重写一次可复位亚秒分频器 */
static uint32_t s_rtc_prescaler = 32767UL;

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

/* 把 2026-01-01 00:00:00 起的日期时间换算为 RTC 32 位秒计数 */
static uint32_t RTC_DateTimeToCounter(uint16_t year, uint8_t month, uint8_t day,
                                      uint8_t hour, uint8_t minute, uint8_t second)
{
    uint32_t days = 0UL;
    uint16_t y;
    uint8_t m;

    for (y = 2026U; y < year; y++)
    {
        days += RTC_IsLeapYear(y) ? 366UL : 365UL;
    }
    for (m = 1U; m < month; m++)
    {
        days += RTC_DaysInMonth(year, m);
    }
    days += (uint32_t)(day - 1U);

    return (days * 86400UL) + ((uint32_t)hour * 3600UL) +
           ((uint32_t)minute * 60UL) + (uint32_t)second;
}

/* 读取编译器写入的本地编译日期和时间（格式固定：Mmm dd yyyy / hh:mm:ss） */
static void RTC_GetBuildDateTime(uint16_t *year, uint8_t *month, uint8_t *day,
                                 uint8_t *hour, uint8_t *minute, uint8_t *second)
{
    static const char mon[12][4] =
    {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    const char *d = __DATE__;
    const char *t = __TIME__;
    uint8_t m = 1U;
    uint8_t i;

    for (i = 0U; i < 12U; i++)
    {
        if (strncmp(d, mon[i], 3U) == 0)
        {
            m = (uint8_t)(i + 1U);
            break;
        }
    }

    *month = m;
    if (d[4] == ' ')
    {
        *day = (uint8_t)(d[5] - '0');
    }
    else
    {
        *day = (uint8_t)(((d[4] - '0') * 10) + (d[5] - '0'));
    }
    *year = (uint16_t)(((d[7] - '0') * 1000) + ((d[8] - '0') * 100) +
                       ((d[9] - '0') * 10) + (d[10] - '0'));

    *hour   = (uint8_t)(((t[0] - '0') * 10) + (t[1] - '0'));
    *minute = (uint8_t)(((t[3] - '0') * 10) + (t[4] - '0'));
    *second = (uint8_t)(((t[6] - '0') * 10) + (t[7] - '0'));
}

/* 本次编译时间对应的 RTC 秒计数 */
static uint32_t RTC_GetBuildCounter(void)
{
    uint16_t y;
    uint8_t m, d, hh, mm, ss;

    RTC_GetBuildDateTime(&y, &m, &d, &hh, &mm, &ss);
    return RTC_DateTimeToCounter(y, m, d, hh, mm, ss);
}

void BSP_RTC_Init(void)
{
    uint32_t timeout;
    uint32_t build;
    uint32_t now;
    uint32_t stamp;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);
    build = RTC_GetBuildCounter();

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
            s_rtc_prescaler = 32767UL;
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
            s_rtc_prescaler = 39999UL;
        }

        /* 首次上电 / 备份域掉电：从本次编译的电脑本地时间开始走时 */
        RTC_SetCounter(build);
        RTC_WaitForLastTask();
        BKP_WriteBackupRegister(BKP_DR1, RTC_BKP_MAGIC);

        /* 备份寄存器记录本次编译时间戳，防止旧固件的时间被继续沿用 */
        stamp = build ^ RTC_BKP_BUILD_TAG_XOR;
        BKP_WriteBackupRegister(BKP_DR2, (uint16_t)(stamp & 0xFFFFUL));
        BKP_WriteBackupRegister(BKP_DR3, (uint16_t)(stamp >> 16));
    }
    else
    {
        /* 备份域已有时间，确保 RTC 时钟开启 */
        RCC_RTCCLKCmd(ENABLE);
        RTC_WaitForSynchro();

        if ((RCC->BDCR & 0x00000300UL) == RCC_RTCCLKSource_LSE)
        {
            s_rtc_prescaler = 32767UL;
        }
        else
        {
            s_rtc_prescaler = 39999UL;
        }

        now = RTC_GetCounter();
        stamp = build ^ RTC_BKP_BUILD_TAG_XOR;

        /* 换了新固件：若 RTC 还停留在旧时间（早于本次编译时间），则用编译时间校准；
         * 若 RTC 已经比编译时间更新（例如已由串口与电脑同步过），保持现有走时。 */
        if ((now < build) ||
            (BKP_ReadBackupRegister(BKP_DR2) != (uint16_t)(stamp & 0xFFFFUL)) ||
            (BKP_ReadBackupRegister(BKP_DR3) != (uint16_t)(stamp >> 16)))
        {
            if (now < build)
            {
                RTC_WaitForLastTask();
                RTC_SetCounter(build);
                RTC_WaitForLastTask();
                RTC_SetPrescaler(s_rtc_prescaler);
                RTC_WaitForLastTask();
            }
            BKP_WriteBackupRegister(BKP_DR2, (uint16_t)(stamp & 0xFFFFUL));
            BKP_WriteBackupRegister(BKP_DR3, (uint16_t)(stamp >> 16));
        }
    }
}

/* 供串口校时命令调用：设置成功返回 1，日期时间非法返回 0 */
uint8_t BSP_RTC_SetDateTime(uint16_t year, uint8_t month, uint8_t day,
                            uint8_t hour, uint8_t minute, uint8_t second)
{
    uint32_t counter;

    if ((year < 2026U) || (year > 2099U) || (month < 1U) || (month > 12U))
    {
        return 0U;
    }
    if ((day < 1U) || (day > RTC_DaysInMonth(year, month)))
    {
        return 0U;
    }
    if ((hour > 23U) || (minute > 59U) || (second > 59U))
    {
        return 0U;
    }

    counter = RTC_DateTimeToCounter(year, month, day, hour, minute, second);

    RTC_WaitForLastTask();
    RTC_SetCounter(counter);
    RTC_WaitForLastTask();
    RTC_SetPrescaler(s_rtc_prescaler);   /* 复位亚秒分频器，新的整秒从此刻开始 */
    RTC_WaitForLastTask();

    return 1U;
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
