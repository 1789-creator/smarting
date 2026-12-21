/**
 * @file    bsp_rtc.h
 * @brief   STM32F103 内部 RTC 驱动接口（LSE 32.768kHz，失败时回退 LSI）
 */
#ifndef __BSP_RTC_H
#define __BSP_RTC_H

#include "stm32f10x.h"

void BSP_RTC_Init(void);
void BSP_RTC_GetDateTime(uint16_t *year, uint8_t *month, uint8_t *day,
                         uint8_t *hour, uint8_t *minute, uint8_t *second);
uint8_t BSP_RTC_SetDateTime(uint16_t year, uint8_t month, uint8_t day,
                            uint8_t hour, uint8_t minute, uint8_t second);

#endif /* __BSP_RTC_H */
