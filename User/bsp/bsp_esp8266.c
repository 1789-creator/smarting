/**
 * @file    bsp_esp8266.c
 * @brief   野火指南者板载 ESP8266：AT 配置 WiFi，再进入 TCP 透明传输
 *
 * 硬件（原理图 + 官方底板说明）：
 *   USART3_TX -> PB10 -> ESP8266 URXD (W_RX)
 *   USART3_RX -> PB11 <- ESP8266 UTXD (W_TX)
 *   WIFI_EN   -> PB8  (高电平使能)
 *   WIFI_RST  -> PB9  (低电平复位)
 *   3V3/GND 需要接到 ESP8266 的 W_3V3/W_GND（按板子右侧的跳线说明）
 *
 * 透明传输模式（AT+CIPMODE=1）：AT+CIPSEND 出现 '>' 后，USART3 收发就是纯 TCP 字节，
 * 这样 MQTT 二进制报文不需要在 +IPD 文本和二进制之间反复转义，任何支持 AT 的 ESP8266 都能用。
 */
#include "bsp_esp8266.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>

#define ESP8266_USART          USART3
#define ESP8266_RX_BUF_SIZE    1024U
#define ESP8266_RESP_BUF_SIZE  384U

static volatile uint8_t  s_rx_buf[ESP8266_RX_BUF_SIZE];
static volatile uint16_t s_rx_head = 0U;
static volatile uint16_t s_rx_tail = 0U;
static uint8_t s_transparent = 0U;
static char s_resp[ESP8266_RESP_BUF_SIZE];

static void ESP8266_WriteRaw(const uint8_t *data, uint16_t len)
{
    uint16_t i;

    for (i = 0U; i < len; i++)
    {
        while (USART_GetFlagStatus(ESP8266_USART, USART_FLAG_TXE) == RESET)
        {
        }
        USART_SendData(ESP8266_USART, data[i]);
    }
    while (USART_GetFlagStatus(ESP8266_USART, USART_FLAG_TC) == RESET)
    {
    }
}

/* 从 USART3 接收环形缓冲区取一个字节，超时返回 -1 */
int ESP8266_ReadRawByte(uint32_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();
    TickType_t wait = pdMS_TO_TICKS(timeout_ms);
    uint8_t ch;

    while (s_rx_head == s_rx_tail)
    {
        if ((TickType_t)(xTaskGetTickCount() - start) >= wait)
        {
            return -1;
        }
        vTaskDelay(1);
    }

    ch = s_rx_buf[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1U) % ESP8266_RX_BUF_SIZE);
    return (int)ch;
}

void ESP8266_FlushRx(void)
{
    s_rx_tail = s_rx_head;
}

const char *ESP8266_GetLastResponse(void)
{
    return s_resp;
}

void USART3_IRQHandler(void)
{
    uint8_t ch;
    uint16_t next;

    if (USART_GetITStatus(ESP8266_USART, USART_IT_RXNE) != RESET)
    {
        ch = (uint8_t)USART_ReceiveData(ESP8266_USART);
        next = (uint16_t)((s_rx_head + 1U) % ESP8266_RX_BUF_SIZE);
        if (next != s_rx_tail)
        {
            s_rx_buf[s_rx_head] = ch;
            s_rx_head = next;
        }
    }
    if (USART_GetFlagStatus(ESP8266_USART, USART_FLAG_ORE) != RESET)
    {
        (void)USART_ReceiveData(ESP8266_USART);
    }
}

/* 一直读到出现 expect 字符串、超时或收到 ERROR/FAIL。s_resp 保存上一次响应供调试。 */
static uint8_t ESP8266_WaitText(const char *expect, uint32_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();
    TickType_t wait = pdMS_TO_TICKS(timeout_ms);
    uint16_t idx = 0U;
    int ch;

    s_resp[0] = '\0';
    while ((TickType_t)(xTaskGetTickCount() - start) < wait)
    {
        ch = ESP8266_ReadRawByte(5U);
        if (ch < 0)
        {
            continue;
        }
        if (idx < (ESP8266_RESP_BUF_SIZE - 1U))
        {
            s_resp[idx++] = (char)ch;
            s_resp[idx] = '\0';
        }
        else
        {
            memmove(s_resp, s_resp + 128, ESP8266_RESP_BUF_SIZE - 129U);
            idx = (uint16_t)(ESP8266_RESP_BUF_SIZE - 129U);
            s_resp[idx++] = (char)ch;
            s_resp[idx] = '\0';
        }

        if ((strstr(s_resp, "ERROR") != 0) || (strstr(s_resp, "FAIL") != 0))
        {
            return 0U;
        }
        if (strstr(s_resp, expect) != 0)
        {
            return 1U;
        }
    }
    return 0U;
}

static uint8_t ESP8266_Command(const char *cmd, const char *expect, uint32_t timeout_ms)
{
    char line[192];
    uint16_t n;

    ESP8266_FlushRx();
    n = (uint16_t)snprintf(line, sizeof(line), "%s\r\n", cmd);
    if (n >= sizeof(line))
    {
        n = (uint16_t)(sizeof(line) - 1U);
    }
    ESP8266_WriteRaw((const uint8_t *)line, n);
    return ESP8266_WaitText(expect, timeout_ms);
}

void ESP8266_Init(void)
{
    GPIO_InitTypeDef gpio;
    NVIC_InitTypeDef nvic;
    USART_InitTypeDef usart;

    s_transparent = 0U;
    s_rx_head = 0U;
    s_rx_tail = 0U;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

    /* PB10 = USART3_TX 复用推挽输出 */
    gpio.GPIO_Pin = GPIO_Pin_10;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &gpio);

    /* PB11 = USART3_RX 浮空输入 */
    gpio.GPIO_Pin = GPIO_Pin_11;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &gpio);

    /* PB8 = WIFI_EN 高有效；PB9 = WIFI_RST 低有效 */
    gpio.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);
    GPIO_SetBits(GPIOB, GPIO_Pin_8);   /* 使能 ESP8266 */
    GPIO_SetBits(GPIOB, GPIO_Pin_9);   /* 释放复位 */

    usart.USART_BaudRate = 115200;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(ESP8266_USART, &usart);
    USART_Cmd(ESP8266_USART, ENABLE);
    USART_ITConfig(ESP8266_USART, USART_IT_RXNE, ENABLE);

    nvic.NVIC_IRQChannel = USART3_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 6;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}

void ESP8266_ResetModule(void)
{
    s_transparent = 0U;
    GPIO_ResetBits(GPIOB, GPIO_Pin_9);
    vTaskDelay(pdMS_TO_TICKS(20));
    GPIO_SetBits(GPIOB, GPIO_Pin_9);
    ESP8266_FlushRx();
    vTaskDelay(pdMS_TO_TICKS(500));
    /* 不强制等待 ready：部分固件启动时不打印，直接试 AT 即可 */
    (void)ESP8266_WaitText("ready", 2000U);
}

uint8_t ESP8266_JoinWiFi(const char *ssid, const char *password)
{
    char cmd[192];
    uint16_t n;

    ESP8266_FlushRx();
    if (ESP8266_Command("AT", "OK", 1500U) == 0U)
    {
        return 0U;
    }
    (void)ESP8266_Command("ATE0", "OK", 1000U);
    if (ESP8266_Command("AT+CWMODE=1", "OK", 1500U) == 0U)
    {
        return 0U;
    }

    n = (uint16_t)snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
    if (n >= sizeof(cmd))
    {
        return 0U;
    }
    if (ESP8266_Command(cmd, "OK", 20000U) == 0U)
    {
        return 0U;
    }
    if (ESP8266_Command("AT+CIPMUX=0", "OK", 1500U) == 0U)
    {
        return 0U;
    }
    return 1U;
}

uint8_t ESP8266_OpenTcpTransparent(const char *host, uint16_t port, uint8_t use_tls)
{
    char cmd[192];
    uint16_t n;
    const char *enter = "AT+CIPSEND\r\n";

    if (s_transparent != 0U)
    {
        return 0U;
    }
    /* TCP 模式用透明传输；SSL 模式按 ESP8266 AT 的 SSL 方式建立连接。
     * 注意：部分老版本 ESP8266 AT 固件不支持 SSL 透明传输，如果返回 ERROR，
     * 请更新 ESP-AT 固件，或使用电脑端 Tools/mqtt_serial_bridge.py（TLS）。 */
    if (use_tls != 0U)
    {
        if (ESP8266_Command("AT+CIPMODE=0", "OK", 1500U) == 0U)
        {
            return 0U;
        }
        (void)ESP8266_Command("AT+CIPSSLSIZE=4096", "OK", 1000U);
        (void)ESP8266_Command("AT+CIPSSLCCONF=0", "OK", 1000U);
        n = (uint16_t)snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"SSL\",\"%s\",%u", host, (unsigned int)port);
    }
    else
    {
        if (ESP8266_Command("AT+CIPMODE=1", "OK", 1500U) == 0U)
        {
            return 0U;
        }
        n = (uint16_t)snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u", host, (unsigned int)port);
    }
    if (n >= sizeof(cmd))
    {
        return 0U;
    }
    if (ESP8266_Command(cmd, "CONNECT", 15000U) == 0U)
    {
        return 0U;
    }

    ESP8266_FlushRx();
    ESP8266_WriteRaw((const uint8_t *)enter, (uint16_t)strlen(enter));
    if (ESP8266_WaitText(">", 2000U) == 0U)
    {
        return 0U;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP8266_FlushRx();
    s_transparent = 1U;
    return 1U;
}

/* 透明模式下直接向 TCP 连接写字节；返回成功发送的字节数 */
uint32_t ESP8266_SendRaw(const uint8_t *data, uint16_t len)
{
    if (s_transparent == 0U)
    {
        return 0UL;
    }
    ESP8266_WriteRaw(data, len);
    return (uint32_t)len;
}
