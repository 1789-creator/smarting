/**
 * @file    bsp_mpu6050.h
 * @brief   MPU6050 六轴传感器加速度计驱动接口（软件 I2C：SCL=PB6，SDA=PB7）
 */
#ifndef __BSP_MPU6050_H
#define __BSP_MPU6050_H

#include "stm32f10x.h"

uint8_t MPU6050_Init(void);
uint8_t MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az);
uint8_t MPU6050_GetDeviceId(void);
uint8_t MPU6050_IsPresent(void);
uint8_t MPU6050_GetBusLines(void);
uint8_t MPU6050_GetAltBusLines(void);
uint8_t MPU6050_ScanBus(uint8_t *addr_list, uint8_t max_count);

#endif /* __BSP_MPU6050_H */
