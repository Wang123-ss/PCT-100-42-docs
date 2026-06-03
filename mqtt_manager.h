#ifndef __MQTT_MANAGER_H
#define __MQTT_MANAGER_H

#include "Arduino.h"
#include <WiFi.h>
#include <PubSubClient.h>

/* MQTT 默认参数（按通信协议约定） */
#define MQTT_DEFAULT_BROKER     "47.98.170.180"
#define MQTT_DEFAULT_PORT       8081
#define MQTT_DEFAULT_USER       "dzdx_emqx"
#define MQTT_DEFAULT_PASS       "Jp4!sQ7$"
#define MQTT_DEFAULT_DEVICE_ID  "PCT_100_999"

/* MQTT 重连间隔 (ms) — 指数退避起点 */
#define MQTT_RECONNECT_MS       5000
/* MQTT 重连最大间隔 (ms) — 指数退避上限 */
#define MQTT_RECONNECT_MAX_MS   120000
/* MQTT 状态上报间隔 (ms) */
#define MQTT_REPORT_INTERVAL_MS 5000

/* MQTT 主题模板 — 运行时根据 device_id 拼接 */
/* 实际主题: chemctrl/{device_id}/status, chemctrl/{device_id}/command */

/* MQTT 配置结构体 */
struct MqttConfig {
    char broker[64];
    uint16_t port;
    char username[32];
    char password[32];
    char device_id[32];
};

/* 回调类型：收到下发控制消息 */
typedef void (*mqtt_control_callback_t)(const char *topic, const char *payload, unsigned int length);

void mqtt_manager_init(void);
void mqtt_manager_task(void);
uint8_t mqtt_is_connected(void);
void mqtt_publish_status(const char *json);
void mqtt_set_control_callback(mqtt_control_callback_t cb);

/* 获取动态拼接的主题字符串（长度不超过 64 字节） */
void mqtt_get_status_topic(char *buf, size_t size);
void mqtt_get_command_topic(char *buf, size_t size);

/* 运行时读写配置（供串口配置使用） */
void mqtt_get_config(MqttConfig *cfg);
void mqtt_set_config(const MqttConfig *cfg);
void mqtt_save_config(void);
void mqtt_load_config(void);
void mqtt_apply_config(void);   /* 使用当前配置重新连接 MQTT */

#endif
