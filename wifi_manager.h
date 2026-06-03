#ifndef __WIFI_MANAGER_H
#define __WIFI_MANAGER_H

#include "Arduino.h"

#define WIFI_RECONNECT_MS 10000
#define WIFI_CONNECT_TIMEOUT_MS 15000

void wifi_manager_init(void);
void wifi_manager_task(void);
uint8_t wifi_is_connected(void);
uint8_t wifi_is_interactive(void);
const char* wifi_get_ip_str(void);

/* 供外部统一串口路由使用：处理一行串口输入 */
void wifi_manager_process_line(const char *line);

#endif
