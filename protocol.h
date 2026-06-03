#ifndef __PROTOCOL_H
#define __PROTOCOL_H

#include "Arduino.h"

/*
 * 通信协议定义（按 chemctrl 约定）

   1. 设备→服务器 状态上报 (chemctrl/{device_id}/status):
      {
        "temperature": 25.3,
        "light": 680,
        "mode": "auto",
        "key1_lock": true,
        "relay3": false,
        "relay4": true,
        "temp_threshold": 40.0,
        "light_threshold": 320
      }

   2. 服务器→设备 远程控制 (chemctrl/{device_id}/command):
      支持的命令:
      - set_relay:   relay: 3|4, value: true/false  (relay3=灯光, relay4=风机)
      - set_mode:    mode: "auto"/"manual"
      - get_status:  无额外参数，立即上报
      - set_threshold: temp: 数值, light: 数值
      - reboot:      无额外参数，远程重启
*/

/* 生成状态上报 JSON */
void protocol_build_status_json(char *buf, size_t buf_size,
                                float temperature,
                                uint32_t light_mv,
                                const char *mode_str,
                                uint8_t key1_on,
                                uint8_t relay3_on,
                                uint8_t relay4_on,
                                float temp_threshold,
                                uint32_t light_threshold);

/* 解析下发控制指令，返回 true 表示成功解析 */
uint8_t protocol_parse_command(const char *json);

/* 获取解析结果 */
const char* protocol_get_cmd(void);
int protocol_get_relay_num(void);
uint8_t protocol_get_value_bool(void);
const char* protocol_get_mode_str(void);
float protocol_get_temp_threshold(void);
uint32_t protocol_get_light_threshold(void);    /* mV 值（兼容） */
float protocol_get_light_threshold_lux(void);   /* lux 值 */

/* 远程配置阈值读写 */
void protocol_get_thresholds(float *temp_thresh, uint32_t *light_thresh);
void protocol_set_thresholds(float temp_thresh, uint32_t light_thresh);
void protocol_save_thresholds(void);
void protocol_load_thresholds(void);

#endif
