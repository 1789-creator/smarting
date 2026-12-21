/* DHT11 单总线温湿度传感器接口 */
#ifndef __BSP_DHT11_H
#define __BSP_DHT11_H

#include "stm32f10x.h"

#define DHT11_OK          0U   /* 读取成功 */
#define DHT11_ERR_NOACK   1U   /* 无响应 */
#define DHT11_ERR_CHECK   2U   /* 校验错误 */

/* 初始化 DHT11 数据线和微秒延时 */
void DHT11_Init(void);

/*
 * 读取一次温湿度
 * hi/hd: 湿度整数/小数，ti/td: 温度整数/小数
 * 返回 DHT11_OK 表示成功
 */
uint8_t DHT11_Read(uint8_t *hi, uint8_t *hd, uint8_t *ti, uint8_t *td);
uint8_t DHT11_GetPinLevel(void);

#endif
