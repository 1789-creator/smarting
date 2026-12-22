/* 应用层接口 */
#ifndef __APP_H
#define __APP_H

#include "stm32f10x.h"

void App_Init(void);

/* 供 MQTT 任务读取的当前设备状态快照 */
typedef struct
{
    uint8_t  dht_valid;
    int16_t  temp10;
    int16_t  humi10;
    uint32_t steps;
    uint8_t  step_available;
    uint8_t  page;
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
} AppTelemetry_t;

void App_GetTelemetry(AppTelemetry_t *out);

/* MQTT 远程命令：成功返回 1，并把可读结果写入 reply；返回 0 表示未知命令或参数错误 */
uint8_t App_RemoteCommand(const char *cmd, char *reply, uint16_t reply_size);

#endif
