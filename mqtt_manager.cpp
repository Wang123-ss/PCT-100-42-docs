#include "mqtt_manager.h"
#include <Preferences.h>
#include "led.h"
#include "wifi_manager.h"

/* ---- 静态变量 ---- */
static WiFiClient wifi_client;
static PubSubClient mqtt_client(wifi_client);

static MqttConfig cfg;
static uint8_t mqtt_connected = 0;
static unsigned long last_reconnect_ms = 0;
static unsigned long reconnect_backoff = MQTT_RECONNECT_MS;
static mqtt_control_callback_t control_cb = NULL;

/* 连接状态机 */
static uint8_t connecting = 0;
static unsigned long connect_start_ms = 0;

/* 动态主题缓冲区 */
static char topic_status[64] = "";
static char topic_command[64] = "";

/* ---- 内部辅助 ---- */

static void build_topics(void)
{
    snprintf(topic_status,  sizeof(topic_status),  "chemctrl/%s/status",  cfg.device_id);
    snprintf(topic_command, sizeof(topic_command), "chemctrl/%s/command", cfg.device_id);
}

static void mqtt_event_callback(char *topic, byte *payload, unsigned int length)
{
    /* 确保 payload 以 '\0' 结尾 */
    if (length >= 512) length = 511;
    payload[length] = '\0';

    Serial.print("[MQTT] 收到主题: ");
    Serial.print(topic);
    Serial.print(" 内容: ");
    Serial.println((char *)payload);

    if (strcmp(topic, topic_command) == 0)
    {
        if (control_cb)
        {
            control_cb(topic, (const char *)payload, length);
        }
    }
}

static const char* mqtt_errstr(int rc)
{
    switch (rc)
    {
        case -4: return "连接超时(TCP不通或端口错误)";
        case -3: return "网络错误";
        case -2: return "无网络";
        case -1: return "连接超时";
        case  1: return "协议版本不支持";
        case  2: return "ClientID被拒绝(可能重复ID)";
        case  3: return "服务器不可用";
        case  4: return "用户名或密码错误";
        case  5: return "未授权";
        default: return "未知错误";
    }
}

static void mqtt_do_connect(void)
{
    if (mqtt_client.connected()) return;

    connecting = 1;
    connect_start_ms = millis();

    /* 先彻底断开旧连接，确保干净状态 */
    mqtt_client.disconnect();
    wifi_client.stop();

    /* 重新构建主题（device_id 可能已变更） */
    build_topics();

    Serial.print("[MQTT] 正在连接 ");
    Serial.print(cfg.broker);
    Serial.print(":");
    Serial.print(cfg.port);
    Serial.print(" 设备ID=");
    Serial.print(cfg.device_id);
    Serial.print(" ...");

    mqtt_client.setServer(cfg.broker, cfg.port);
    mqtt_client.setCallback(mqtt_event_callback);

    /* 设置 keepalive 为 30s */
    mqtt_client.setKeepAlive(30);

    const char *user = (strlen(cfg.username) > 0) ? cfg.username : NULL;
    const char *pass = (strlen(cfg.password) > 0) ? cfg.password : NULL;

    if (mqtt_client.connect(cfg.device_id, user, pass))
    {
        mqtt_connected = 1;
        connecting = 0;
        reconnect_backoff = MQTT_RECONNECT_MS;  /* 连接成功，重置退避 */
        Serial.println(" 成功!");

        /* 订阅命令主题 */
        mqtt_client.subscribe(topic_command);
        Serial.print("[MQTT] 已订阅: ");
        Serial.println(topic_command);
    }
    else
    {
        connecting = 0;
        int state = mqtt_client.state();
        Serial.print(" 失败, rc=");
        Serial.print(state);
        Serial.print(" (");
        Serial.print(mqtt_errstr(state));
        Serial.println(")");
    }
}

/* ---- 公开接口 ---- */

void mqtt_manager_init(void)
{
    mqtt_connected = 0;
    connecting = 0;
    last_reconnect_ms = 0;
    control_cb = NULL;

    /* 从 Flash 加载配置 */
    mqtt_load_config();
    build_topics();

    /* 设置 TCP 超时，避免 MQTT 连接时长时间阻塞主循环 */
    wifi_client.setTimeout(3);

    Serial.println("[MQTT] 模块初始化完成");
    Serial.print("[MQTT] Broker: ");
    Serial.println(cfg.broker);
    Serial.print("[MQTT] Device ID: ");
    Serial.println(cfg.device_id);
    Serial.print("[MQTT] 状态主题: ");
    Serial.println(topic_status);
    Serial.print("[MQTT] 命令主题: ");
    Serial.println(topic_command);

    /* 警告：使用默认 device_id */
    if (strcmp(cfg.device_id, MQTT_DEFAULT_DEVICE_ID) == 0)
    {
        Serial.println("========================================");
        Serial.println("!! 警告：正在使用默认 Device ID !!");
        Serial.print  ("!! ");
        Serial.println(MQTT_DEFAULT_DEVICE_ID);
        Serial.println("!! 请通过串口设置为唯一序列号:");
        Serial.println("!!   mqtt_set devid <你的唯一ID>");
        Serial.println("!!   mqtt_save");
        Serial.println("!! 多设备使用相同ID会导致互相抢占!");
        Serial.println("========================================");
    }

    /* 分配足够大的缓冲区，避免 JSON payload 截断 */
    mqtt_client.setBufferSize(512);
}

void mqtt_manager_task(void)
{
    unsigned long now = millis();

    /* MQTT 需要 WiFi 已连接 */
    if (!mqtt_connected)
    {
        if (wifi_is_connected() &&
            now - last_reconnect_ms >= reconnect_backoff &&
            !connecting)
        {
            mqtt_do_connect();
            last_reconnect_ms = millis();  /* 在连接尝试之后重置计时 */

            if (!mqtt_connected)
            {
                /* 指数退避：每次失败翻倍，上限 MQTT_RECONNECT_MAX_MS */
                if (reconnect_backoff < MQTT_RECONNECT_MAX_MS)
                {
                    reconnect_backoff *= 2;
                    if (reconnect_backoff > MQTT_RECONNECT_MAX_MS)
                        reconnect_backoff = MQTT_RECONNECT_MAX_MS;
                }
                Serial.print("[MQTT] 下次重连等待 ");
                Serial.print(reconnect_backoff / 1000);
                Serial.println("s");
            }
        }
        return;
    }

    /* 维持 MQTT 心跳 */
    if (!mqtt_client.loop())
    {
        /* loop() 返回 false 表示连接丢失 */
        mqtt_connected = 0;
        Serial.println("[MQTT] 连接丢失，将在下次循环重连");
        return;
    }

    /* 断线重连检测 */
    if (!mqtt_client.connected())
    {
        mqtt_connected = 0;
        last_reconnect_ms = now;
        Serial.println("[MQTT] 检测到断线，准备重连...");
        return;
    }
}

uint8_t mqtt_is_connected(void)
{
    return mqtt_connected && mqtt_client.connected();
}

void mqtt_publish_status(const char *json)
{
    if (!mqtt_is_connected()) return;

    if (mqtt_client.publish(topic_status, json))
    {
        Serial.print("[MQTT] 状态上报: ");
        Serial.println(json);
    }
    else
    {
        Serial.println("[MQTT] 状态上报失败!");
        mqtt_connected = 0;
    }
}

void mqtt_set_control_callback(mqtt_control_callback_t cb)
{
    control_cb = cb;
}

void mqtt_get_status_topic(char *buf, size_t size)
{
    strncpy(buf, topic_status, size - 1);
    buf[size - 1] = '\0';
}

void mqtt_get_command_topic(char *buf, size_t size)
{
    strncpy(buf, topic_command, size - 1);
    buf[size - 1] = '\0';
}

/* ---- 配置读写 ---- */

void mqtt_get_config(MqttConfig *out)
{
    if (out) memcpy(out, &cfg, sizeof(MqttConfig));
}

void mqtt_set_config(const MqttConfig *in)
{
    if (in) memcpy(&cfg, in, sizeof(MqttConfig));
}

void mqtt_save_config(void)
{
    Preferences prefs;
    prefs.begin("mqtt", false);
    prefs.putString("broker", cfg.broker);
    prefs.putUShort("port", cfg.port);
    prefs.putString("user", cfg.username);
    prefs.putString("pass", cfg.password);
    prefs.putString("devid", cfg.device_id);
    prefs.end();
    Serial.println("[MQTT] 配置已保存到 Flash");
}

void mqtt_load_config(void)
{
    Preferences prefs;
    prefs.begin("mqtt", true);

    String broker = prefs.getString("broker", "");
    if (broker.length() > 0)
    {
        strncpy(cfg.broker, broker.c_str(), sizeof(cfg.broker) - 1);
        cfg.broker[sizeof(cfg.broker) - 1] = '\0';
    }
    else
    {
        strncpy(cfg.broker, MQTT_DEFAULT_BROKER, sizeof(cfg.broker) - 1);
    }

    cfg.port = prefs.getUShort("port", 0);
    if (cfg.port == 0) cfg.port = MQTT_DEFAULT_PORT;

    String user = prefs.getString("user", "");
    if (user.length() > 0)
    {
        strncpy(cfg.username, user.c_str(), sizeof(cfg.username) - 1);
        cfg.username[sizeof(cfg.username) - 1] = '\0';
    }
    else
    {
        strncpy(cfg.username, MQTT_DEFAULT_USER, sizeof(cfg.username) - 1);
    }

    String pass = prefs.getString("pass", "");
    if (pass.length() > 0)
    {
        strncpy(cfg.password, pass.c_str(), sizeof(cfg.password) - 1);
        cfg.password[sizeof(cfg.password) - 1] = '\0';
    }
    else
    {
        strncpy(cfg.password, MQTT_DEFAULT_PASS, sizeof(cfg.password) - 1);
    }

    String devid = prefs.getString("devid", "");
    if (devid.length() > 0)
    {
        strncpy(cfg.device_id, devid.c_str(), sizeof(cfg.device_id) - 1);
        cfg.device_id[sizeof(cfg.device_id) - 1] = '\0';
    }
    else
    {
        strncpy(cfg.device_id, MQTT_DEFAULT_DEVICE_ID, sizeof(cfg.device_id) - 1);
    }

    prefs.end();
}

void mqtt_apply_config(void)
{
    /* 断开当前连接，彻底清理后使用新配置重连 */
    mqtt_client.disconnect();
    wifi_client.stop();           /* 彻底关闭 TCP 连接 */
    mqtt_connected = 0;
    connecting = 0;
    last_reconnect_ms = 0;
    reconnect_backoff = MQTT_RECONNECT_MS;  /* 重置退避，确保立即尝试重连 */

    /* 使用新 device_id 重建主题 */
    build_topics();

    Serial.print("[MQTT] 配置已更新, device_id=");
    Serial.print(cfg.device_id);
    Serial.print(" 状态主题=");
    Serial.print(topic_status);
    Serial.print(" 命令主题=");
    Serial.println(topic_command);
    Serial.println("[MQTT] 将在下次循环重新连接");
}
