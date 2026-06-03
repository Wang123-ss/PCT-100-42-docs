#ifndef __SERIAL_CONFIG_H
#define __SERIAL_CONFIG_H

#include "Arduino.h"

/*
 * 串口配置命令 — 用于通过串口写入 MQTT 参数并保存到 Flash
 *
 * 命令格式: mqtt_set <key> <value>
 *
 * 支持的 key:
 *   broker    — MQTT Broker 地址
 *   port      — MQTT 端口
 *   user      — MQTT 用户名
 *   pass      — MQTT 密码
 *   devid     — 设备 ID
 *
 * 查看当前配置: mqtt_show
 * 保存并应用:   mqtt_save
 * 恢复出厂配置: mqtt_reset
 *
 * 示例:
 *   mqtt_set broker 192.168.1.100
 *   mqtt_set port 1883
 *   mqtt_set user admin
 *   mqtt_set pass 123456
 *   mqtt_set devid PCT_100_002
 *   mqtt_save
 *   mqtt_show
 */

void serial_config_init(void);
void serial_config_process_line(const char *line);

#endif
