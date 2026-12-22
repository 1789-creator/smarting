/**
 * @file    bsp_mqtt.c
 * @brief   精简 MQTT 3.1.1 客户端（CONNECT / PUBLISH / SUBSCRIBE / PING / DISCONNECT）
 *
 * 通过 ESP8266 的 TCP 透明传输发送原始 MQTT 二进制报文，不依赖 ESP8266 固件是否
 * 带 AT+MQTT 命令。支持：
 *   - 用户名/密码认证（非空时自动写入 CONNECT）
 *   - Clean Session、Keep Alive
 *   - Last Will（掉线后 Broker 自动发布 offline）
 *   - QoS 0 发布、QoS 0 订阅
 *   - 解析 Broker 下发的 QoS 0/1 PUBLISH（QoS 1 会回 PUBACK）
 */
#include "bsp_mqtt.h"
#include "bsp_esp8266.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

#define MQTT_TX_BUF_SIZE    512U
#define MQTT_RX_BUF_SIZE    512U

static uint8_t s_tx[MQTT_TX_BUF_SIZE];
static uint8_t s_rx[MQTT_RX_BUF_SIZE];
static uint8_t s_header = 0U;
static uint16_t s_rx_len = 0U;
static uint16_t s_packet_id = 0U;

static uint16_t MQTT_PutString(uint8_t *p, const char *s)
{
    uint16_t n = (uint16_t)strlen(s);
    p[0] = (uint8_t)(n >> 8);
    p[1] = (uint8_t)(n & 0xFFU);
    if (n != 0U)
    {
        memcpy(p + 2, s, n);
    }
    return (uint16_t)(n + 2U);
}

static uint16_t MQTT_PutRemaining(uint8_t *p, uint32_t len)
{
    uint16_t n = 0U;
    do
    {
        uint8_t b = (uint8_t)(len % 128U);
        len /= 128U;
        if (len != 0U)
        {
            b |= 0x80U;
        }
        p[n++] = b;
    } while (len != 0U);
    return n;
}

/* 读取一帧原始 MQTT 报文：0=超时无数据，1=成功，-1=错误 */
static int MQTT_ReadFrame(uint32_t first_timeout_ms)
{
    int c;
    uint32_t rem = 0UL;
    uint32_t mult = 1UL;
    uint16_t i;
    uint8_t len_bytes = 0U;

    do
    {
        c = ESP8266_ReadRawByte(first_timeout_ms);
        if (c < 0)
        {
            return 0;
        }
    } while ((c == '\r') || (c == '\n'));

    s_header = (uint8_t)c;
    if ((s_header == 0x00U) || (s_header == 0xFFU))
    {
        return -1;
    }

    for (;;)
    {
        c = ESP8266_ReadRawByte(1000U);
        if (c < 0)
        {
            return -1;
        }
        rem += ((uint32_t)(c & 0x7FU)) * mult;
        if ((c & 0x80U) == 0U)
        {
            break;
        }
        mult *= 128UL;
        len_bytes++;
        if (len_bytes >= 4U)
        {
            return -1;
        }
    }

    if (rem >= MQTT_RX_BUF_SIZE)
    {
        return -1;
    }
    s_rx_len = (uint16_t)rem;
    for (i = 0U; i < s_rx_len; i++)
    {
        c = ESP8266_ReadRawByte(1000U);
        if (c < 0)
        {
            return -1;
        }
        s_rx[i] = (uint8_t)c;
    }
    return 1;
}

static void MQTT_PublishAck(uint8_t packet_type, uint16_t packet_id)
{
    uint8_t ack[4];

    ack[0] = packet_type;
    ack[1] = 0x02U;
    ack[2] = (uint8_t)(packet_id >> 8);
    ack[3] = (uint8_t)(packet_id & 0xFFU);
    (void)ESP8266_SendRaw(ack, 4U);
}

uint8_t MQTT_Connect(const char *client_id,
                     const char *username, const char *password,
                     const char *will_topic, const char *will_payload,
                     uint16_t keepalive_sec)
{
    uint32_t rem = 10UL;
    uint16_t pos = 0U;
    uint16_t n;
    uint8_t flags = 0x02U;   /* Clean Session */
    uint8_t use_user = ((username != 0) && (username[0] != '\0')) ? 1U : 0U;
    uint8_t use_pass = ((password != 0) && (password[0] != '\0')) ? 1U : 0U;
    uint8_t use_will = ((will_topic != 0) && (will_topic[0] != '\0')) ? 1U : 0U;
    TickType_t start;
    int r;

    if ((client_id == 0) || (client_id[0] == '\0'))
    {
        return 0U;
    }
    if ((use_pass != 0U) && (use_user == 0U))
    {
        use_pass = 0U;   /* MQTT 3.1.1：没有用户名时不能只用密码 */
    }
    if (use_user != 0U)
    {
        flags |= 0x80U;
    }
    if (use_pass != 0U)
    {
        flags |= 0x40U;
    }
    if (use_will != 0U)
    {
        flags |= 0x04U | 0x20U;   /* Will Flag + Will Retain */
    }

    rem += (uint16_t)strlen(client_id) + 2U;
    if (use_will != 0U)
    {
        rem += (uint16_t)strlen(will_topic) + 2U;
        rem += (uint16_t)strlen(will_payload ? will_payload : "") + 2U;
    }
    if (use_user != 0U)
    {
        rem += (uint16_t)strlen(username) + 2U;
    }
    if (use_pass != 0U)
    {
        rem += (uint16_t)strlen(password) + 2U;
    }
    if ((rem + 5U) > MQTT_TX_BUF_SIZE)
    {
        return 0U;
    }

    s_packet_id = 0U;
    s_tx[pos++] = 0x10U;
    pos = (uint16_t)(pos + MQTT_PutRemaining(&s_tx[pos], rem));
    s_tx[pos++] = 0x00U;   /* Protocol Name "MQTT" */
    s_tx[pos++] = 0x04U;
    s_tx[pos++] = 'M';
    s_tx[pos++] = 'Q';
    s_tx[pos++] = 'T';
    s_tx[pos++] = 'T';
    s_tx[pos++] = 0x04U;   /* Protocol Level 4 = MQTT 3.1.1 */
    s_tx[pos++] = flags;
    s_tx[pos++] = (uint8_t)(keepalive_sec >> 8);
    s_tx[pos++] = (uint8_t)(keepalive_sec & 0xFFU);

    n = MQTT_PutString(&s_tx[pos], client_id);
    pos = (uint16_t)(pos + n);
    if (use_will != 0U)
    {
        n = MQTT_PutString(&s_tx[pos], will_topic);
        pos = (uint16_t)(pos + n);
        n = MQTT_PutString(&s_tx[pos], (will_payload != 0) ? will_payload : "");
        pos = (uint16_t)(pos + n);
    }
    if (use_user != 0U)
    {
        n = MQTT_PutString(&s_tx[pos], username);
        pos = (uint16_t)(pos + n);
    }
    if (use_pass != 0U)
    {
        n = MQTT_PutString(&s_tx[pos], password);
        pos = (uint16_t)(pos + n);
    }

    if (ESP8266_SendRaw(s_tx, pos) != (uint32_t)pos)
    {
        return 0U;
    }

    start = xTaskGetTickCount();
    while ((TickType_t)(xTaskGetTickCount() - start) < pdMS_TO_TICKS(5000U))
    {
        r = MQTT_ReadFrame(500U);
        if (r < 0)
        {
            return 0U;
        }
        if (r == 1)
        {
            if ((s_header >> 4) == 2U)   /* CONNACK */
            {
                if ((s_rx_len >= 2U) && (s_rx[1] == 0x00U))
                {
                    return 1U;
                }
                return 0U;
            }
        }
    }
    return 0U;
}

uint8_t MQTT_Publish(const char *topic, const uint8_t *payload,
                     uint16_t payload_len, uint8_t retain)
{
    uint16_t tlen;
    uint16_t pos = 0U;
    uint32_t rem;

    if ((topic == 0) || ((payload == 0) && (payload_len != 0U)))
    {
        return 0U;
    }
    tlen = (uint16_t)strlen(topic);
    rem = (uint32_t)tlen + 2UL + (uint32_t)payload_len;
    if ((tlen == 0U) || ((rem + 5U) > MQTT_TX_BUF_SIZE))
    {
        return 0U;
    }

    s_tx[pos++] = (uint8_t)(0x30U | ((retain != 0U) ? 0x01U : 0x00U));
    pos = (uint16_t)(pos + MQTT_PutRemaining(&s_tx[pos], rem));
    s_tx[pos++] = (uint8_t)(tlen >> 8);
    s_tx[pos++] = (uint8_t)(tlen & 0xFFU);
    memcpy(&s_tx[pos], topic, tlen);
    pos = (uint16_t)(pos + tlen);
    if (payload_len != 0U)
    {
        memcpy(&s_tx[pos], payload, payload_len);
        pos = (uint16_t)(pos + payload_len);
    }

    return (ESP8266_SendRaw(s_tx, pos) == (uint32_t)pos) ? 1U : 0U;
}

uint8_t MQTT_Subscribe(const char *topic, uint8_t qos)
{
    uint16_t tlen;
    uint16_t pos = 0U;
    uint32_t rem;

    if ((topic == 0) || ((qos != 0U) && (qos != 1U)))
    {
        return 0U;
    }
    tlen = (uint16_t)strlen(topic);
    rem = (uint32_t)tlen + 5UL;   /* PacketID(2) + topic_len(2)+topic + requested QoS(1) */
    if ((tlen == 0U) || ((rem + 5U) > MQTT_TX_BUF_SIZE))
    {
        return 0U;
    }

    s_packet_id++;
    if (s_packet_id == 0U)
    {
        s_packet_id = 1U;
    }
    s_tx[pos++] = 0x82U;   /* SUBSCRIBE */
    pos = (uint16_t)(pos + MQTT_PutRemaining(&s_tx[pos], rem));
    s_tx[pos++] = (uint8_t)(s_packet_id >> 8);
    s_tx[pos++] = (uint8_t)(s_packet_id & 0xFFU);
    s_tx[pos++] = (uint8_t)(tlen >> 8);
    s_tx[pos++] = (uint8_t)(tlen & 0xFFU);
    memcpy(&s_tx[pos], topic, tlen);
    pos = (uint16_t)(pos + tlen);
    s_tx[pos++] = qos;

    return (ESP8266_SendRaw(s_tx, pos) == (uint32_t)pos) ? 1U : 0U;
}

void MQTT_Ping(void)
{
    static const uint8_t ping[2] = {0xC0U, 0x00U};
    (void)ESP8266_SendRaw(ping, 2U);
}

void MQTT_Disconnect(void)
{
    static const uint8_t disc[2] = {0xE0U, 0x00U};
    (void)ESP8266_SendRaw(disc, 2U);
}

int MQTT_Poll(MQTT_Message *msg)
{
    int r;
    uint8_t type;
    uint8_t flags;
    uint8_t qos;
    uint16_t tlen;
    uint16_t pos;
    uint16_t packet_id = 0U;

    if (msg == 0)
    {
        return -1;
    }
    r = MQTT_ReadFrame(5U);
    if (r <= 0)
    {
        return r;
    }

    type = (uint8_t)(s_header >> 4);
    if (type == 3U)   /* PUBLISH */
    {
        flags = (uint8_t)(s_header & 0x0FU);
        qos = (uint8_t)((flags >> 1) & 0x03U);
        if ((s_rx_len < 2U) || (qos == 3U))
        {
            return -1;
        }
        tlen = (uint16_t)(((uint16_t)s_rx[0] << 8) | s_rx[1]);
        if ((tlen == 0U) || (tlen >= MQTT_MAX_TOPIC_LEN) ||
            ((uint32_t)tlen + 2UL > s_rx_len))
        {
            return -1;
        }
        memcpy(msg->topic, &s_rx[2], tlen);
        msg->topic[tlen] = '\0';
        pos = (uint16_t)(2U + tlen);
        if (qos > 0U)
        {
            if ((uint16_t)(pos + 2U) > s_rx_len)
            {
                return -1;
            }
            packet_id = (uint16_t)(((uint16_t)s_rx[pos] << 8) | s_rx[pos + 1U]);
            pos = (uint16_t)(pos + 2U);
        }
        if ((uint16_t)(s_rx_len - pos) > MQTT_MAX_PAYLOAD_LEN)
        {
            return -1;
        }
        msg->payload_len = (uint16_t)(s_rx_len - pos);
        if (msg->payload_len != 0U)
        {
            memcpy(msg->payload, &s_rx[pos], msg->payload_len);
        }
        msg->qos = qos;
        msg->retain = (uint8_t)(flags & 0x01U);

        if (qos == 1U)
        {
            MQTT_PublishAck(0x40U, packet_id);   /* PUBACK */
        }
        else if (qos == 2U)
        {
            /* 本端订阅 QoS0，正常不会走到这里；安全回 PUBREC 避免 Broker 卡住 */
            MQTT_PublishAck(0x50U, packet_id);
        }
        return 1;
    }
    if ((type == 4U) || (type == 5U) || (type == 9U) ||
        (type == 13U) || (type == 14U))
    {
        return 2;   /* PUBACK / PUBREC / SUBACK / PINGRESP / DISCONNECT */
    }
    return -1;
}
