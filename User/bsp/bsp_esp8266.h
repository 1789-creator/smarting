/**
 * @file    bsp_esp8266.h
 * @brief   板载 ESP8266 AT 固件驱动（USART3 PB10/PB11）— WiFi + TCP 透明传输
 */
#ifndef __BSP_ESP8266_H
#define __BSP_ESP8266_H

#include "stm32f10x.h"

void     ESP8266_Init(void);
void     ESP8266_ResetModule(void);
uint8_t  ESP8266_JoinWiFi(const char *ssid, const char *password);
uint8_t  ESP8266_OpenTcpTransparent(const char *host, uint16_t port, uint8_t use_tls);
uint32_t ESP8266_SendRaw(const uint8_t *data, uint16_t len);
int      ESP8266_ReadRawByte(uint32_t timeout_ms);
void     ESP8266_FlushRx(void);
const char *ESP8266_GetLastResponse(void);

#endif /* __BSP_ESP8266_H */
