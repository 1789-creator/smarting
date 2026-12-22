/**
 * @file    mqtt_config.h
 * @brief   WiFi / MQTT 参数配置（复制或直接修改这里的 WiFi、Broker、主题）
 *
 * MQTT 采用 MQTT 3.1.1、QoS 0；可按 Broker 要求选择 TCP 1883 或 TLS 8883。
 * WiFi SSID 留空时固件不会启动联网，其他功能（测温湿度/计步/校时）照常运行。
 */
#ifndef __MQTT_CONFIG_H
#define __MQTT_CONFIG_H

/* ===== 1. WiFi ===== */
#define MQTT_WIFI_SSID          ""                  /* 只支持 2.4GHz WiFi */
#define MQTT_WIFI_PASSWORD      ""

/* ===== 2. MQTT Broker ===== */
/* 公共测试 Broker；私有服务器按实际地址修改 */
#define MQTT_BROKER_HOST        "broker.emqx.io"
#define MQTT_BROKER_PORT        1883U
#define MQTT_USE_TLS            0U                  /* TLS 服务器改为 1，端口通常 8883 */
#define MQTT_USERNAME           ""                  /* 无认证留空 */
#define MQTT_PASSWORD           ""
#define MQTT_CLIENT_ID          "smarting_249051191072"
#define MQTT_KEEPALIVE_SEC      60U

/* ===== 3. 主题（统一前缀，便于一次订阅整台设备） ===== */
#define MQTT_TOPIC_PREFIX       "smarting/249051191072"
/* 自动拼接为:
 *   <prefix>/telemetry  固件每 MQTT_PUBLISH_PERIOD_MS 发布一次 JSON 温湿度/步数/时间
 *   <prefix>/status     在线状态 online/offline（retained + 遗嘱消息）
 *   <prefix>/cmd        订阅的远程命令主题
 *   <prefix>/response   命令执行结果
 */

/* ===== 4. 上报周期 ===== */
#define MQTT_PUBLISH_PERIOD_MS  5000UL

/* 总开关：改成 0 可彻底不创建 MQTT 任务 */
#define MQTT_ENABLE             1

#endif /* __MQTT_CONFIG_H */
