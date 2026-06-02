#include "led.h"
#include "relay.h"
#include "key.h"
#include "exti.h"
#include "sensor.h"
#include "display.h"
#include "wifi_manager.h"

#define MODE_MANUAL 0
#define MODE_AUTO   1

#define FAN_ON_TEMP_C  30.0f
#define FAN_OFF_TEMP_C 30.0f
#define LIGHT_ON_MV    1000
#define LIGHT_OFF_MV   1000
#define AUTO_LOG_MS    1000

uint8_t system_mode = MODE_AUTO;
uint8_t relay_state_index = 0;
unsigned long last_auto_log = 0;
unsigned long last_temp_error_log = 0;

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
    Serial.println("进入自动模式，光敏mV低灭灯，光敏mV高开灯");
}

void auto_control_task(void)
{
    float temperature = sensor_get_temperature_c();
    uint32_t light_mv = sensor_get_light_mv();
    unsigned long now = millis();

    if (sensor_temperature_valid())
    {
        if (temperature >= FAN_ON_TEMP_C)
        {
            fan_power_set(1);
        }
        else if (temperature <= FAN_OFF_TEMP_C)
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

    if (light_mv <= LIGHT_ON_MV)
    {
        lamp_power_set(0);
    }
    else if (light_mv >= LIGHT_OFF_MV)
    {
        lamp_power_set(1);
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
    wifi_manager_init();
    if (wifi_is_connected())
    {
        led_set_state(LED_STATE_WIFI_CONNECTED);
    }
    else
    {
        led_set_state(LED_STATE_WIFI_DISCONNECTED);
    }
    Serial.println("PCT-100 自动模式启动，光敏mV低灭灯，光敏mV高开灯");
}

void loop()
{
    key_task();
    sensor_task();
    led_task();
    wifi_manager_task();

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
                           sensor_light_mv_to_lux(LIGHT_ON_MV),
                           key1_state == KEY_PRESSED,
                           lamp_power_get_state(), fan_power_get_state(),
                           system_mode == MODE_AUTO,
                           wifi_is_connected(), wifi_get_ip_str());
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
