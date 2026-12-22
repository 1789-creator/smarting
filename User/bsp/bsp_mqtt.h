/**
 * @file    bsp_mqtt.h
 * @brief   轻量 MQTT 3.1.1 客户端（QoS 0，基于 ESP8266 TCP 透明传输）
 */
#ifndef __BSP_MQTT_H
#define __BSP_MQTT_H

#include "stm32f10x.h"

#define MQTT_MAX_TOPIC_LEN    96U
#define MQTT_MAX_PAYLOAD_LEN  256U

typedef struct
{
    char     topic[MQTT_MAX_TOPIC_LEN];
    uint8_t  payload[MQTT_MAX_PAYLOAD_LEN];
    uint16_t payload_len;
    uint8_t  qos;
    uint8_t  retain;
} MQTT_Message;

uint8_t MQTT_Connect(const char *client_id,
                     const char *username, const char *password,
                     const char *will_topic, const char *will_payload,
                     uint16_t keepalive_sec);
uint8_t MQTT_Publish(const char *topic, const uint8_t *payload,
                     uint16_t payload_len, uint8_t retain);
uint8_t MQTT_Subscribe(const char *topic, uint8_t qos);
void    MQTT_Ping(void);
void    MQTT_Disconnect(void);

/* 0=暂时没有报文，1=收到 PUBLISH（填好 msg），2=收到其他控制报文，-1=数据错误/连接断开 */
int     MQTT_Poll(MQTT_Message *msg);

#endif /* __BSP_MQTT_H */
