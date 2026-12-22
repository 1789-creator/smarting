/**
 * @file    app_mqtt.c
 * @brief   MQTT 应用任务：ESP8266 联网 → MQTT 连接 → 定时上报 → 接收远程命令
 *
 * 上报主题：<prefix>/telemetry  JSON 温湿度、步数、时间
 * 状态主题：<prefix>/status     online（连接后 retained 发布）/ offline（Last Will + 主动断开）
 * 命令主题：<prefix>/cmd        订阅，支持的命令见下方 s_help
 * 回复主题：<prefix>/response   每条命令的执行结果
 */
#include "app_mqtt.h"
#include "mqtt_config.h"
#include "app.h"
#include "bsp_esp8266.h"
#include "bsp_mqtt.h"
#include "bsp_usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>

static char s_topic_telemetry[96];
static char s_topic_status[96];
static char s_topic_cmd[96];
static char s_topic_response[96];
static MQTT_Message s_msg;
static char s_payload[256];
static char s_cmd[128];
static char s_reply[96];

static const char s_help[] =
    "Commands: PING, STATUS, TIME?, TIME=YYYY-MM-DD HH:MM:SS, "
    "STEPS?, STEPS=0, PAGE=0, PAGE=1, PAGE_TOGGLE, "
    "KEY1/LED_TOGGLE, KEY2/BEEP_TOGGLE, HELP";

static uint8_t MQTT_Topic(char *dst, uint16_t size, const char *suffix)
{
    int n = snprintf(dst, size, "%s/%s", MQTT_TOPIC_PREFIX, suffix);
    return ((n > 0) && ((uint16_t)n < size)) ? 1U : 0U;
}

static uint8_t MQTT_BuildTopics(void)
{
    return MQTT_Topic(s_topic_telemetry, (uint16_t)sizeof(s_topic_telemetry), "telemetry") &&
           MQTT_Topic(s_topic_status, (uint16_t)sizeof(s_topic_status), "status") &&
           MQTT_Topic(s_topic_cmd, (uint16_t)sizeof(s_topic_cmd), "cmd") &&
           MQTT_Topic(s_topic_response, (uint16_t)sizeof(s_topic_response), "response");
}

static uint16_t MQTT_BuildTelemetry(char *buf, uint16_t size)
{
    AppTelemetry_t t;
    char temp_buf[16], humi_buf[16];
    const char *temp_s = "null";
    const char *humi_s = "null";
    int n;

    App_GetTelemetry(&t);
    if (t.dht_valid != 0U)
    {
        (void)snprintf(temp_buf, sizeof(temp_buf), "%d.%d",
                       (int)(t.temp10 / 10), (int)(t.temp10 % 10));
        (void)snprintf(humi_buf, sizeof(humi_buf), "%d.%d",
                       (int)(t.humi10 / 10), (int)(t.humi10 % 10));
        temp_s = temp_buf;
        humi_s = humi_buf;
    }
    n = snprintf(buf, size,
                 "{\"device\":\"%s\",\"temp_c\":%s,\"humi_pct\":%s,"
                 "\"steps\":%lu,\"step_ok\":%s,\"page\":%u,"
                 "\"time\":\"%04u-%02u-%02u %02u:%02u:%02u\"}",
                 MQTT_CLIENT_ID, temp_s, humi_s, (unsigned long)t.steps,
                 (t.step_available != 0U) ? "true" : "false", (unsigned int)t.page,
                 (unsigned int)t.year, (unsigned int)t.month, (unsigned int)t.day,
                 (unsigned int)t.hour, (unsigned int)t.minute, (unsigned int)t.second);

    if ((n <= 0) || ((uint16_t)n >= size))
    {
        return 0U;
    }
    return (uint16_t)n;
}

static uint8_t MQTT_PublishTelemetry(void)
{
    uint16_t n = MQTT_BuildTelemetry(s_payload, (uint16_t)sizeof(s_payload));
    if (n == 0U)
    {
        return 0U;
    }
    return MQTT_Publish(s_topic_telemetry, (const uint8_t *)s_payload, n, 0U);
}

static void MQTT_PublishResponse(const char *text)
{
    uint16_t n = (uint16_t)strlen(text);
    if (n > MQTT_MAX_PAYLOAD_LEN)
    {
        n = MQTT_MAX_PAYLOAD_LEN;
    }
    (void)MQTT_Publish(s_topic_response, (const uint8_t *)text, n, 0U);
}

static void MQTT_HandleMessage(const MQTT_Message *msg)
{
    uint16_t len;

    if (strcmp(msg->topic, s_topic_cmd) != 0)
    {
        return;
    }
    len = msg->payload_len;
    if (len >= sizeof(s_cmd))
    {
        len = (uint16_t)(sizeof(s_cmd) - 1U);
    }
    memcpy(s_cmd, msg->payload, len);
    s_cmd[len] = '\0';
    while ((len > 0U) &&
           ((s_cmd[len - 1U] == '\r') || (s_cmd[len - 1U] == '\n') ||
            (s_cmd[len - 1U] == ' ') || (s_cmd[len - 1U] == '\t')))
    {
        s_cmd[--len] = '\0';
    }

    if (strcmp(s_cmd, "STATUS") == 0)
    {
        uint16_t n = MQTT_BuildTelemetry(s_payload, (uint16_t)sizeof(s_payload));
        if (n != 0U)
        {
            (void)MQTT_Publish(s_topic_response, (const uint8_t *)s_payload, n, 0U);
        }
        return;
    }
    if (strcmp(s_cmd, "HELP") == 0)
    {
        MQTT_PublishResponse(s_help);
        return;
    }

    (void)App_RemoteCommand(s_cmd, s_reply, (uint16_t)sizeof(s_reply));
    if (s_reply[0] == '\0')
    {
        (void)strcpy(s_reply, "ERR");
    }
    MQTT_PublishResponse(s_reply);
}

static void vMqttTask(void *pv)
{
    TickType_t now;
    TickType_t last_pub;
    TickType_t last_ping;
    uint8_t waiting_pong;
    int r;

    (void)pv;

    if ((MQTT_WIFI_SSID[0] == '\0') || (strcmp(MQTT_WIFI_SSID, "YOUR_WIFI_SSID") == 0))
    {
        BSP_USART_SendString("MQTT disabled: set WiFi SSID/password in User/app/mqtt_config.h\r\n");
        vTaskDelete(NULL);
        return;
    }
    if (MQTT_BuildTopics() == 0U)
    {
        BSP_USART_SendString("MQTT disabled: MQTT_TOPIC_PREFIX too long\r\n");
        vTaskDelete(NULL);
        return;
    }

    ESP8266_Init();
    ESP8266_ResetModule();
    for (;;)
    {
        BSP_USART_SendString("MQTT: connecting WiFi...\r\n");
        if (ESP8266_JoinWiFi(MQTT_WIFI_SSID, MQTT_WIFI_PASSWORD) == 0U)
        {
            BSP_USART_SendString("MQTT: WiFi join failed\r\n");
            ESP8266_ResetModule();
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }
        BSP_USART_SendString("MQTT: WiFi OK, opening connection...\r\n");
        if (ESP8266_OpenTcpTransparent(MQTT_BROKER_HOST, MQTT_BROKER_PORT, MQTT_USE_TLS) == 0U)
        {
            BSP_USART_SendString("MQTT: TCP/TLS connect failed\r\n");
            ESP8266_ResetModule();
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        if (MQTT_Connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD,
                         s_topic_status, "offline", MQTT_KEEPALIVE_SEC) == 0U)
        {
            BSP_USART_SendString("MQTT: broker connect failed\r\n");
            ESP8266_ResetModule();
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        (void)MQTT_Subscribe(s_topic_cmd, 0U);
        (void)MQTT_Publish(s_topic_status, (const uint8_t *)"online", 6U, 1U);
        (void)MQTT_PublishTelemetry();
        now = xTaskGetTickCount();
        last_pub = now;
        last_ping = now;
        waiting_pong = 0U;
        BSP_USART_SendString("MQTT: connected\r\n");

        for (;;)
        {
            r = MQTT_Poll(&s_msg);
            if (r < 0)
            {
                BSP_USART_SendString("MQTT: connection lost\r\n");
                break;
            }
            now = xTaskGetTickCount();
            if (r > 0)
            {
                waiting_pong = 0U;
                MQTT_HandleMessage(&s_msg);
            }
            else if (r == 2)
            {
                waiting_pong = 0U;   /* PINGRESP / SUBACK 等控制报文也说明链路正常 */
            }

            if ((TickType_t)(now - last_pub) >= pdMS_TO_TICKS(MQTT_PUBLISH_PERIOD_MS))
            {
                last_pub = now;
                (void)MQTT_PublishTelemetry();
            }
            /* 即使一直在 QoS0 发布，也要定期发 PINGREQ 并等待 PINGRESP 判断断线 */
            if ((waiting_pong == 0U) &&
                ((TickType_t)(now - last_ping) >=
                 pdMS_TO_TICKS((uint32_t)MQTT_KEEPALIVE_SEC * 500UL)))
            {
                MQTT_Ping();
                last_ping = now;
                waiting_pong = 1U;
            }
            if ((waiting_pong != 0U) &&
                ((TickType_t)(now - last_ping) >=
                 pdMS_TO_TICKS((uint32_t)MQTT_KEEPALIVE_SEC * 1000UL)))
            {
                BSP_USART_SendString("MQTT: keepalive timeout\r\n");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }

        /* 主动断线：先发 retained offline，再留一点时间让 ESP8266 把报文发到网络 */
        (void)MQTT_Publish(s_topic_status, (const uint8_t *)"offline", 7U, 1U);
        vTaskDelay(pdMS_TO_TICKS(200));
        MQTT_Disconnect();
        vTaskDelay(pdMS_TO_TICKS(200));
        ESP8266_ResetModule();
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void App_MqttInit(void)
{
#if MQTT_ENABLE
    (void)xTaskCreate(vMqttTask, "mqtt", configMINIMAL_STACK_SIZE * 8, NULL, 1, NULL);
#endif
}
