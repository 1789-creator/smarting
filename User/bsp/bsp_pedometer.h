/**
 * @file    bsp_pedometer.h
 * @brief   MPU6050 加速度计步算法接口
 */
#ifndef __BSP_PEDOMETER_H
#define __BSP_PEDOMETER_H

#include "stm32f10x.h"

typedef struct
{
    int16_t  ax;
    int16_t  ay;
    int16_t  az;
    uint32_t dyn;
    uint32_t steps;
    uint8_t  armed;
    uint8_t  resting;
} BSP_Pedometer_Debug_t;

void     BSP_Pedometer_Init(void);
uint32_t BSP_Pedometer_Update(int16_t ax, int16_t ay, int16_t az, uint32_t now_ms);
uint32_t BSP_Pedometer_GetSteps(void);
void     BSP_Pedometer_GetDebug(BSP_Pedometer_Debug_t *out);
void     BSP_Pedometer_Reset(void);

#endif /* __BSP_PEDOMETER_H */
