#include "version.h"
#include "led.h"
#include "relay.h"
#include "key.h"
#include "exti.h"
#include "sensor.h"
#include "display.h"
#include "wifi_manager.h"
#include "mqtt_manager.h"
#include "protocol.h"
#include "serial_config.h"

#define MODE_MANUAL 0
#define MODE_AUTO   1

/* 动态阈值（可从远程 set_threshold 或串口修改） */
static float   g_temp_threshold  = 40.0f;
static float   g_light_threshold = 320.0f;  /* lux */

/* 自动控制用的实际阈值 */
#define FAN_ON_TEMP_C    30.0f
#define FAN_OFF_TEMP_C   29.5f
#define LIGHT_ON_MV      1900
#define LIGHT_OFF_MV     1700
/* 光照阈值动态系数（终端下发的 light_threshold 是 lux，这里是 mV 映射） */

#define AUTO_LOG_MS 1000

uint8_t system_mode = MODE_AUTO;
uint8_t relay_state_index = 0;
unsigned long last_auto_log = 0;
unsigned long last_temp_error_log = 0;

/* 设备 ID（运行时从 MQTT 配置读取） */
static char device_id_str[32] = DEVICE_ID;

/* ---- 辅助 ---- */

void print_relay_state(uint8_t state)
{
    Serial.print("继电器状态：");
    Serial.print((state & 0x02) ? '1' : '0');
    Serial.println((state & 0x01) ? '1' : '0');
}

void set_manual_relay_state(uint8_t state)
{
    relay_state_index = state & 0x03;
    usb_power_set_state(relay_state_index);
}

void force_power_off(void)
{
    set_manual_relay_state(0);
}

void enter_manual_mode(void)
{
    system_mode = MODE_MANUAL;
    force_power_off();
    Serial.println("进入手动模式，继电器已关闭");
}

void enter_auto_mode(void)
{
    system_mode = MODE_AUTO;
    Serial.println("进入自动模式，光照不足开灯，光照充足关灯");
}

void auto_control_task(void)
{
    float temperature = sensor_get_temperature_c();
    uint32_t light_mv = sensor_get_light_mv();
    unsigned long now = millis();

    if (sensor_temperature_valid())
    {
        /* 使用动态阈值：超过 temp_threshold 开风扇，低于 temp_threshold-2 关风扇 */
        if (temperature >= g_temp_threshold)
        {
            fan_power_set(1);
        }
        else if (temperature <= g_temp_threshold - 2.0f)
        {
            fan_power_set(0);
        }
    }
    else if (now - last_temp_error_log >= AUTO_LOG_MS && !wifi_is_interactive())
    {
        last_temp_error_log = now;
        Serial.print("DS18B20温度读取失败，原因=");
        switch (sensor_temperature_error())
        {
            case SENSOR_TEMP_NO_PRESENCE:
                Serial.print("未检测到传感器");
                break;
            case SENSOR_TEMP_READ_RESET_FAIL:
                Serial.print("读取前复位失败");
                break;
            case SENSOR_TEMP_CRC_FAIL:
                Serial.print("CRC校验失败");
                break;
            default:
                Serial.print("等待首次转换");
                break;
        }
        Serial.println("，风扇保持上一状态");
    }

    /* 光照阈值使用动态 lux 值
     * 光敏电阻特性：暗→mV高/lux低，亮→mV低/lux高
     * 需求：光照不足（lux低于阈值）时开灯补光，光照充足时关灯
     */
    {
        float light_lux = sensor_light_mv_to_lux(light_mv);
        float off_lux = g_light_threshold + 10.0f;   /* 回差：lux 高于阈值+10 时关灯 */
        float on_lux  = g_light_threshold;            /* lux 低于阈值时开灯 */
        if (light_lux <= on_lux)
        {
            lamp_power_set(1);  /* 光照不足，开灯 */
        }
        else if (light_lux >= off_lux)
        {
            lamp_power_set(0);  /* 光照充足，关灯 */
        }
    }

    if (now - last_auto_log >= AUTO_LOG_MS && !wifi_is_interactive())
    {
        last_auto_log = now;
        Serial.print("自动模式 温度=");
        if (sensor_temperature_valid())
        {
            Serial.print(temperature);
            Serial.print("C");
        }
        else
        {
            Serial.print("无效");
        }
        Serial.print(" 光敏mV=");
        Serial.print(light_mv);
        Serial.print(" 灯泡=");
        Serial.print(lamp_power_get_state() ? "开" : "关");
        Serial.print(" 风扇=");
        Serial.println(fan_power_get_state() ? "开" : "关");
    }
}

/* ---- MQTT 控制回调 ---- */

/* 防抖：防止服务器因多设备ID冲突等原因快速下发矛盾指令 */
#define MODE_DEBOUNCE_MS  3000   /* 模式切换最小间隔 */
#define RELAY_DEBOUNCE_MS 1000   /* 继电器切换最小间隔 */

static void on_mqtt_command(const char *topic, const char *payload, unsigned int length)
{
    static unsigned long last_mode_cmd_ms = 0;
    static unsigned long last_relay_cmd_ms = 0;

    if (!protocol_parse_command(payload)) return;

    const char *cmd = protocol_get_cmd();
    unsigned long now = millis();

    /* set_relay: relay=3灯光, relay=4风机 */
    if (strcmp(cmd, "set_relay") == 0)
    {
        int relay_num = protocol_get_relay_num();
        uint8_t val = protocol_get_value_bool();

        /* 同一继电器短时间内不重复执行 */
        if (now - last_relay_cmd_ms < RELAY_DEBOUNCE_MS)
        {
            Serial.println("[MQTT] set_relay 忽略(防抖)");
            return;
        }
        last_relay_cmd_ms = now;

        if (relay_num == 3)
        {
            if (lamp_power_get_state() == val) return;  /* 已在目标状态 */
            lamp_power_set(val);
            Serial.print("[MQTT] 灯光 -> ");
            Serial.println(val ? "开" : "关");
        }
        else if (relay_num == 4)
        {
            if (fan_power_get_state() == val) return;   /* 已在目标状态 */
            fan_power_set(val);
            Serial.print("[MQTT] 风机 -> ");
            Serial.println(val ? "开" : "关");
        }
        else
        {
            Serial.print("[MQTT] 未知继电器号: ");
            Serial.println(relay_num);
        }
        return;
    }

    /* set_mode */
    if (strcmp(cmd, "set_mode") == 0)
    {
        const char *mode = protocol_get_mode_str();

        /* 模式切换防抖 */
        if (now - last_mode_cmd_ms < MODE_DEBOUNCE_MS)
        {
            Serial.println("[MQTT] set_mode 忽略(防抖)");
            return;
        }
        last_mode_cmd_ms = now;

        if (strcmp(mode, "auto") == 0)
        {
            if (system_mode != MODE_AUTO) enter_auto_mode();
        }
        else if (strcmp(mode, "manual") == 0)
        {
            if (system_mode != MODE_MANUAL) enter_manual_mode();
        }
        Serial.print("[MQTT] 模式 -> ");
        Serial.println(system_mode == MODE_AUTO ? "自动" : "手动");
        return;
    }

    /* get_status: 立即上报 — 设置 last_report_ms=0 让下一轮上报 */
    if (strcmp(cmd, "get_status") == 0)
    {
        Serial.println("[MQTT] 收到 get_status，立即上报");
        /* 通过全局标志触发立即上报 */
        extern unsigned long g_mqtt_force_report;
        g_mqtt_force_report = 1;
        return;
    }

    /* set_threshold */
    if (strcmp(cmd, "set_threshold") == 0)
    {
        float t = protocol_get_temp_threshold();
        float l = protocol_get_light_threshold_lux();
        /* 同步到全局阈值变量 */
        g_temp_threshold  = t;
        g_light_threshold = l;
        protocol_set_thresholds(t, (uint32_t)l);
        protocol_save_thresholds();
        Serial.print("[MQTT] 阈值更新: temp=");
        Serial.print(t);
        Serial.print(" light=");
        Serial.print(l);
        Serial.println("lux");
        return;
    }

    /* reboot */
    if (strcmp(cmd, "reboot") == 0)
    {
        Serial.println("[MQTT] 收到 reboot，设备将在 1 秒后重启...");
        delay(1000);
        ESP.restart();
        return;
    }

    Serial.print("[MQTT] 未知命令: ");
    Serial.println(cmd);
}

/* 立即上报标志 */
unsigned long g_mqtt_force_report = 0;

/* ---- MQTT 状态上报任务 ---- */

/* 上次上报时的快照，用于检测变化 */
static float    last_reported_temp    = -999.0f;
static uint32_t last_reported_light   = 0;
static uint8_t  last_reported_mode    = 0xFF;
static uint8_t  last_reported_lamp    = 0xFF;
static uint8_t  last_reported_fan     = 0xFF;
static float    last_reported_temp_th  = 0;
static float    last_reported_light_th = 0;

static void do_mqtt_report(void)
{
    char json_buf[256];
    float temp = sensor_get_temperature_c();
    uint32_t light_mv = sensor_get_light_mv();
    uint8_t lamp = lamp_power_get_state();
    uint8_t fan  = fan_power_get_state();

    protocol_build_status_json(json_buf, sizeof(json_buf),
                               temp,
                               light_mv,
                               system_mode == MODE_AUTO ? "auto" : "manual",
                               1,
                               lamp,
                               fan,
                               g_temp_threshold,
                               (uint32_t)g_light_threshold);

    mqtt_publish_status(json_buf);

    /* 更新快照 */
    last_reported_temp    = temp;
    last_reported_light   = light_mv;
    last_reported_mode    = system_mode;
    last_reported_lamp    = lamp;
    last_reported_fan     = fan;
    last_reported_temp_th  = g_temp_threshold;
    last_reported_light_th = g_light_threshold;
}

static uint8_t state_changed(void)
{
    if (last_reported_mode != system_mode) return 1;
    if (last_reported_lamp != lamp_power_get_state()) return 1;
    if (last_reported_fan  != fan_power_get_state())  return 1;
    return 0;
}

static void mqtt_report_task(void)
{
    static unsigned long last_report_ms = 0;
    unsigned long now = millis();

    /* 收到 get_status 或状态变化时强制上报 */
    if (g_mqtt_force_report || state_changed())
    {
        g_mqtt_force_report = 0;
        if (mqtt_is_connected())
        {
            do_mqtt_report();
        }
        last_report_ms = now;
        return;
    }

    /* 5秒定时兜底上报 */
    if (!mqtt_is_connected()) return;
    if (now - last_report_ms < MQTT_REPORT_INTERVAL_MS) return;

    last_report_ms = now;
    do_mqtt_report();
}

/* ---- 串口命令路由 ---- */

static char serial_buf[128];
static uint8_t serial_idx = 0;

/*
 * 串口命令统一处理：
 *   mqtt_ 开头的命令 → serial_config 处理
 *   其他命令 → wifi_manager 处理
 */
static void serial_read_task(void)
{
    while (Serial.available())
    {
        char c = Serial.read();
        if (c == '\n' || c == '\r')
        {
            if (serial_idx > 0)
            {
                serial_buf[serial_idx] = '\0';
                serial_idx = 0;

                String line = String(serial_buf);
                line.trim();
                if (line.length() > 0)
                {
                    if (line.startsWith("mqtt_"))
                    {
                        serial_config_process_line(serial_buf);
                    }
                    else
                    {
                        wifi_manager_process_line(serial_buf);
                    }
                }
            }
        }
        else if (serial_idx < (int)sizeof(serial_buf) - 1 && c >= ' ' && c <= '~')
        {
            serial_buf[serial_idx++] = c;
        }
    }
}

/* ---- setup ---- */

void setup()
{
    Serial.begin(115200);
    led_init();
    relay_init();
    sensor_init();
    exti_init();
    display_init();
    display_boot_screen("WiFi连接中...");
    led_set_state(LED_STATE_WIFI_DISCONNECTED);

    /* WiFi 初始化 */
    wifi_manager_init();
    if (wifi_is_connected())
    {
        led_set_state(LED_STATE_WIFI_CONNECTED);
    }
    else
    {
        led_set_state(LED_STATE_WIFI_DISCONNECTED);
    }

    /* MQTT 初始化 */
    mqtt_manager_init();
    mqtt_set_control_callback(on_mqtt_command);

    /* 加载动态阈值 */
    protocol_load_thresholds();
    {
        uint32_t lt;
        protocol_get_thresholds(&g_temp_threshold, &lt);
        g_light_threshold = (float)lt;
    }

    /* 读取当前 device_id */
    {
        MqttConfig mcfg;
        mqtt_get_config(&mcfg);
        if (strlen(mcfg.device_id) > 0)
        {
            strncpy(device_id_str, mcfg.device_id, sizeof(device_id_str) - 1);
            device_id_str[sizeof(device_id_str) - 1] = '\0';
        }
    }

    /* 串口配置命令介绍 */
    serial_config_init();

    Serial.print("PCT-100 V2.0 启动完成 设备ID=");
    Serial.println(device_id_str);
    Serial.println("自动模式启动，光照不足(lux<阈值)开灯，光照充足(lux>阈值+回差)关灯");
}

/* ---- loop ---- */

void loop()
{
    /* 统一串口读取与路由 */
    serial_read_task();

    key_task();
    sensor_task();
    led_task();
    wifi_manager_task();
    mqtt_manager_task();

    /* MQTT 状态上报 */
    mqtt_report_task();

    /* WiFi 状态同步到万色灯 */
    {
        static unsigned long last_led_sync_ms = 0;
        if (millis() - last_led_sync_ms >= 1000)
        {
            last_led_sync_ms = millis();
            if (wifi_is_connected())
            {
                if (led_get_state() != LED_STATE_WIFI_CONNECTED)
                    led_set_state(LED_STATE_WIFI_CONNECTED);
            }
            else
            {
                if (led_get_state() == LED_STATE_WIFI_CONNECTED)
                    led_set_state(LED_STATE_WIFI_DISCONNECTED);
            }
        }
    }

    if (key1_int_flag == 1)
    {
        key_start_debounce(KEY1_ID);
        key1_int_flag = 0;
    }

    if (key2_int_flag == 1)
    {
        key_start_debounce(KEY2_ID);
        key2_int_flag = 0;
    }

    /* 先读 KEY1 状态（内部 key_task 完成消抖），再读 KEY2 事件（捕获刚生成的事件） */
    uint8_t key1_state = key_get_state(KEY1_ID);
    uint8_t key2_event = key_get_event(KEY2_ID);

    /* KEY1 从关闭→打开时，自动切回自动模式 */
    {
        static uint8_t prev_key1 = KEY_RELEASED;
        if (key1_state == KEY_PRESSED && prev_key1 == KEY_RELEASED)
        {
            system_mode = MODE_AUTO;
            Serial.println("总闸打开，自动切换为自动模式");
        }
        prev_key1 = key1_state;
    }

    /* 刷新 OLED — 每 300ms 更新，太快会闪 */
    {
        static unsigned long last_display_ms = 0;
        if (millis() - last_display_ms >= 300) {
            display_update(sensor_get_temperature_c(), sensor_temperature_valid(),
                           sensor_light_mv_to_lux(sensor_get_light_mv()),
                           g_light_threshold,
                           g_temp_threshold,
                           key1_state == KEY_PRESSED,
                           lamp_power_get_state(), fan_power_get_state(),
                           system_mode == MODE_AUTO,
                           wifi_is_connected(), wifi_get_ip_str(),
                           mqtt_is_connected());
            last_display_ms = millis();
        }
    }

    if (key1_state == KEY_RELEASED)
    {
        if (usb_power_get_state_bits() != 0)
        {
            force_power_off();
            Serial.println("KEY1关闭，继电器已强制断开");
        }
        if (key2_event == KEY_EVENT_LONG_PRESS)
        {
            Serial.println("KEY1关闭，模式切换无效");
        }
        return;
    }

    if (key2_event == KEY_EVENT_LONG_PRESS)
    {
        if (system_mode == MODE_MANUAL)
        {
            enter_auto_mode();
        }
        else
        {
            enter_manual_mode();
        }
        return;
    }

    if (system_mode == MODE_AUTO)
    {
        if (key2_event == KEY_EVENT_SHORT_PRESS)
        {
            Serial.println("自动模式下短按无效");
        }
        auto_control_task();
        return;
    }

    if (key2_event == KEY_EVENT_SHORT_PRESS)
    {
        set_manual_relay_state(relay_state_index + 1);
        Serial.println("KEY1打开，KEY2短按，继电器状态已切换");
        print_relay_state(relay_state_index);
    }
}
