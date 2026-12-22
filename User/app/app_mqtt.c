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

static void MQTT_Log(const char *text)
{
    BSP_USART_SendString(text);
}

static uint8_t MQTT_BuildTopics(void)
{
    int n1 = snprintf(s_topic_telemetry, sizeof(s_topic_telemetry), "%s/telemetry", MQTT_TOPIC_PREFIX);
    int n2 = snprintf(s_topic_status, sizeof(s_topic_status), "%s/status", MQTT_TOPIC_PREFIX);
    int n3 = snprintf(s_topic_cmd, sizeof(s_topic_cmd), "%s/cmd", MQTT_TOPIC_PREFIX);
    int n4 = snprintf(s_topic_response, sizeof(s_topic_response), "%s/response", MQTT_TOPIC_PREFIX);
    if ((n1 <= 0) || (n2 <= 0) || (n3 <= 0) || (n4 <= 0) ||
        ((uint16_t)n1 >= sizeof(s_topic_telemetry)) || ((uint16_t)n2 >= sizeof(s_topic_status)) ||
        ((uint16_t)n3 >= sizeof(s_topic_cmd)) || ((uint16_t)n4 >= sizeof(s_topic_response)))
    {
        return 0U;
    }
    return 1U;
}

static uint16_t MQTT_BuildTelemetry(char *buf, uint16_t size)
{
    AppTelemetry_t t;
    int n;

    App_GetTelemetry(&t);
    if (t.dht_valid != 0U)
    {
        n = snprintf(buf, size,
                     "{\"device\":\"%s\",\"temp_c\":%d.%d,\"humi_pct\":%d.%d,"
                     "\"steps\":%lu,\"step_ok\":%s,\"page\":%u,"
                     "\"time\":\"%04u-%02u-%02u %02u:%02u:%02u\"}",
                     MQTT_CLIENT_ID,
                     (int)(t.temp10 / 10), (int)(t.temp10 % 10),
                     (int)(t.humi10 / 10), (int)(t.humi10 % 10),
                     (unsigned long)t.steps,
                     (t.step_available != 0U) ? "true" : "false",
                     (unsigned int)t.page,
                     (unsigned int)t.year, (unsigned int)t.month, (unsigned int)t.day,
                     (unsigned int)t.hour, (unsigned int)t.minute, (unsigned int)t.second);
    }
    else
    {
        n = snprintf(buf, size,
                     "{\"device\":\"%s\",\"temp_c\":null,\"humi_pct\":null,"
                     "\"steps\":%lu,\"step_ok\":%s,\"page\":%u,"
                     "\"time\":\"%04u-%02u-%02u %02u:%02u:%02u\"}",
                     MQTT_CLIENT_ID,
                     (unsigned long)t.steps,
                     (t.step_available != 0U) ? "true" : "false",
                     (unsigned int)t.page,
                     (unsigned int)t.year, (unsigned int)t.month, (unsigned int)t.day,
                     (unsigned int)t.hour, (unsigned int)t.minute, (unsigned int)t.second);
    }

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
    uint8_t ok;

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

    ok = App_RemoteCommand(s_cmd, s_reply, (uint16_t)sizeof(s_reply));
    if (s_reply[0] == '\0')
    {
        snprintf(s_reply, sizeof(s_reply), ok ? "OK" : "ERR");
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
    uint8_t first_connect = 1U;

    (void)pv;

    if ((MQTT_WIFI_SSID[0] == '\0') || (strcmp(MQTT_WIFI_SSID, "YOUR_WIFI_SSID") == 0))
    {
        MQTT_Log("MQTT disabled: set WiFi SSID/password in User/app/mqtt_config.h\r\n");
        vTaskDelete(NULL);
        return;
    }
    if (MQTT_BuildTopics() == 0U)
    {
        MQTT_Log("MQTT disabled: MQTT_TOPIC_PREFIX too long\r\n");
        vTaskDelete(NULL);
        return;
    }

    ESP8266_Init();
    for (;;)
    {
        if (first_connect != 0U)
        {
            ESP8266_ResetModule();
            first_connect = 0U;
        }
        MQTT_Log("MQTT: connecting WiFi...\r\n");
        if (ESP8266_JoinWiFi(MQTT_WIFI_SSID, MQTT_WIFI_PASSWORD) == 0U)
        {
            MQTT_Log("MQTT: WiFi join failed\r\n");
            ESP8266_ResetModule();
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }
        MQTT_Log("MQTT: WiFi OK, opening TCP...\r\n");
        if (ESP8266_OpenTcpTransparent(MQTT_BROKER_HOST, MQTT_BROKER_PORT, MQTT_USE_TLS) == 0U)
        {
            MQTT_Log("MQTT: TCP connect failed\r\n");
            ESP8266_ResetModule();
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        if (MQTT_Connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD,
                         s_topic_status, "offline", MQTT_KEEPALIVE_SEC) == 0U)
        {
            MQTT_Log("MQTT: broker connect failed\r\n");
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
        MQTT_Log("MQTT: connected\r\n");

        for (;;)
        {
            r = MQTT_Poll(&s_msg);
            if (r < 0)
            {
                MQTT_Log("MQTT: connection lost\r\n");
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
                MQTT_Log("MQTT: keepalive timeout\r\n");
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
