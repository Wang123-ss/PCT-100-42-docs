#include "serial_config.h"
#include "mqtt_manager.h"
#include <string.h>

/*
 * 串口配置处理
 *
 * 解析类似 "mqtt_set broker 192.168.1.100" 的命令，
 * 写入 MQTT 配置，最终通过 "mqtt_save" 保存并重连。
 */

static MqttConfig pending_cfg;       /* 待写入的配置 */
static uint8_t cfg_dirty = 0;        /* 是否有未保存的修改 */

void serial_config_init(void)
{
    mqtt_get_config(&pending_cfg);
    cfg_dirty = 0;

    Serial.println();
    Serial.println("========== 串口配置命令 ==========");
    Serial.println(" mqtt_show           - 查看当前 MQTT 配置");
    Serial.println(" mqtt_set broker <ip> - 设置 Broker 地址");
    Serial.println(" mqtt_set port <num>  - 设置端口");
    Serial.println(" mqtt_set user <name> - 设置用户名");
    Serial.println(" mqtt_set pass <pwd>  - 设置密码");
    Serial.println(" mqtt_set devid <id>  - 设置设备 ID");
    Serial.println(" mqtt_save            - 保存配置并重连");
    Serial.println(" mqtt_reset           - 恢复出厂默认配置");
    Serial.println(" mqtt_status          - 查看 MQTT 连接状态");
    Serial.println("===================================");
    Serial.println();
}

static void show_config(void)
{
    MqttConfig show;
    mqtt_get_config(&show);

    Serial.println("-------- MQTT 当前配置 --------");
    Serial.print("  Broker:     ");
    Serial.println(show.broker);
    Serial.print("  Port:       ");
    Serial.println(show.port);
    Serial.print("  Username:   ");
    Serial.println(strlen(show.username) > 0 ? show.username : "(无)");
    Serial.print("  Password:   ");
    Serial.println(strlen(show.password) > 0 ? "******" : "(无)");
    Serial.print("  Device ID:  ");
    Serial.println(show.device_id);
    Serial.print("  连接状态:   ");
    Serial.println(mqtt_is_connected() ? "已连接" : "未连接");

    if (cfg_dirty)
    {
        Serial.println("  ** 有未保存的修改 **");
        Serial.print("  待定 Broker: ");
        Serial.println(pending_cfg.broker);
        Serial.print("  待定 Port:   ");
        Serial.println(pending_cfg.port);
    }
    Serial.println("-------------------------------");
}

static void show_mqtt_status(void)
{
    Serial.print("MQTT 连接状态: ");
    Serial.println(mqtt_is_connected() ? "已连接" : "未连接");

    MqttConfig show;
    mqtt_get_config(&show);
    Serial.print("Broker: ");
    Serial.print(show.broker);
    Serial.print(":");
    Serial.println(show.port);
}

void serial_config_process_line(const char *line)
{
    /* 去掉行首尾空白 */
    while (*line == ' ' || *line == '\t') line++;

    char cmd_line[128];
    strncpy(cmd_line, line, sizeof(cmd_line) - 1);
    cmd_line[sizeof(cmd_line) - 1] = '\0';

    /* 分割命令和参数 */
    char *saveptr;
    char *cmd = strtok_r(cmd_line, " ", &saveptr);
    if (!cmd) return;

    /* mqtt_show */
    if (strcmp(cmd, "mqtt_show") == 0)
    {
        show_config();
        return;
    }

    /* mqtt_status */
    if (strcmp(cmd, "mqtt_status") == 0)
    {
        show_mqtt_status();
        return;
    }

    /* mqtt_save */
    if (strcmp(cmd, "mqtt_save") == 0)
    {
        mqtt_set_config(&pending_cfg);
        mqtt_save_config();
        mqtt_apply_config();
        cfg_dirty = 0;
        Serial.println("[串口配置] 配置已保存并应用");
        show_config();
        return;
    }

    /* mqtt_reset */
    if (strcmp(cmd, "mqtt_reset") == 0)
    {
        MqttConfig defaults;
        strncpy(defaults.broker, MQTT_DEFAULT_BROKER, sizeof(defaults.broker) - 1);
        defaults.port = MQTT_DEFAULT_PORT;
        strncpy(defaults.username, MQTT_DEFAULT_USER, sizeof(defaults.username) - 1);
        strncpy(defaults.password, MQTT_DEFAULT_PASS, sizeof(defaults.password) - 1);
        strncpy(defaults.device_id, MQTT_DEFAULT_DEVICE_ID, sizeof(defaults.device_id) - 1);

        mqtt_set_config(&defaults);
        mqtt_save_config();
        mqtt_apply_config();
        cfg_dirty = 0;
        Serial.println("[串口配置] 已恢复出厂默认配置");
        show_config();
        return;
    }

    /* mqtt_set <key> <value> */
    if (strcmp(cmd, "mqtt_set") == 0)
    {
        char *key = strtok_r(NULL, " ", &saveptr);
        /* 剩余部分即为 value（可能包含空格，如密码） */
        char *val = saveptr;

        if (!key || !val || *val == '\0')
        {
            Serial.println("用法: mqtt_set <broker|port|user|pass|devid> <value>");
            return;
        }

        /* 去除 val 前导空白 */
        while (*val == ' ' || *val == '\t') val++;

        if (strcmp(key, "broker") == 0)
        {
            strncpy(pending_cfg.broker, val, sizeof(pending_cfg.broker) - 1);
            pending_cfg.broker[sizeof(pending_cfg.broker) - 1] = '\0';
            Serial.print("[串口配置] Broker -> ");
            Serial.println(pending_cfg.broker);
            cfg_dirty = 1;
        }
        else if (strcmp(key, "port") == 0)
        {
            int p = atoi(val);
            if (p > 0 && p <= 65535)
            {
                pending_cfg.port = (uint16_t)p;
                Serial.print("[串口配置] Port -> ");
                Serial.println(pending_cfg.port);
                cfg_dirty = 1;
            }
            else
            {
                Serial.println("端口号无效 (1-65535)");
            }
        }
        else if (strcmp(key, "user") == 0)
        {
            strncpy(pending_cfg.username, val, sizeof(pending_cfg.username) - 1);
            pending_cfg.username[sizeof(pending_cfg.username) - 1] = '\0';
            Serial.print("[串口配置] Username -> ");
            Serial.println(pending_cfg.username);
            cfg_dirty = 1;
        }
        else if (strcmp(key, "pass") == 0)
        {
            strncpy(pending_cfg.password, val, sizeof(pending_cfg.password) - 1);
            pending_cfg.password[sizeof(pending_cfg.password) - 1] = '\0';
            Serial.println("[串口配置] Password 已更新");
            cfg_dirty = 1;
        }
        else if (strcmp(key, "devid") == 0)
        {
            strncpy(pending_cfg.device_id, val, sizeof(pending_cfg.device_id) - 1);
            pending_cfg.device_id[sizeof(pending_cfg.device_id) - 1] = '\0';
            Serial.print("[串口配置] Device ID -> ");
            Serial.println(pending_cfg.device_id);
            cfg_dirty = 1;
        }
        else
        {
            Serial.print("未知配置项: ");
            Serial.println(key);
            Serial.println("支持: broker, port, user, pass, devid");
        }
        return;
    }

    /* 不匹配任何已知命令 — 静默忽略，让 wifi_manager 的 serial 处理有机会响应 */
}
