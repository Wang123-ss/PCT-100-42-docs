#include "protocol.h"
#include <ArduinoJson.h>
#include <Preferences.h>

/* ---- 解析结果存储 ---- */
static char parsed_cmd[32] = "";
static int parsed_relay_num = 0;
static uint8_t parsed_value_bool = 0;
static char parsed_mode_str[16] = "";
static float parsed_temp_thresh = 40.0f;
static uint32_t parsed_light_thresh = 320;
static float parsed_light_thresh_lux = 320.0f;  /* lux */

/* ---- 动态阈值（可从远程配置或串口修改） ---- */
static float g_temp_threshold = 40.0f;
static uint32_t g_light_threshold = 320;

/* ---- 公开接口 ---- */

void protocol_build_status_json(char *buf, size_t buf_size,
                                float temperature,
                                uint32_t light_mv,
                                const char *mode_str,
                                uint8_t key1_on,
                                uint8_t relay3_on,
                                uint8_t relay4_on,
                                float temp_threshold,
                                uint32_t light_threshold)
{
    JsonDocument doc;

    doc["temperature"]    = temperature;
    doc["light"]          = light_mv;
    doc["mode"]           = mode_str;
    doc["key1_lock"]      = key1_on ? true : false;
    doc["relay3"]         = relay3_on ? true : false;
    doc["relay4"]         = relay4_on ? true : false;
    doc["temp_threshold"] = temp_threshold;
    doc["light_threshold"] = light_threshold;

    serializeJson(doc, buf, buf_size);
}

uint8_t protocol_parse_command(const char *json)
{
    /* 清空上次结果 */
    parsed_cmd[0] = '\0';
    parsed_relay_num = 0;
    parsed_value_bool = 0;
    parsed_mode_str[0] = '\0';
    parsed_temp_thresh = 40.0f;
    parsed_light_thresh = 320;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);

    if (err)
    {
        Serial.print("[协议] JSON 解析失败: ");
        Serial.println(err.c_str());
        return 0;
    }

    const char *cmd = doc["cmd"];
    if (!cmd)
    {
        Serial.println("[协议] 缺少 cmd 字段");
        return 0;
    }

    strncpy(parsed_cmd, cmd, sizeof(parsed_cmd) - 1);
    parsed_cmd[sizeof(parsed_cmd) - 1] = '\0';

    /* 提取各命令参数 */
    if (doc.containsKey("relay"))
    {
        parsed_relay_num = doc["relay"];
    }

    if (doc.containsKey("value"))
    {
        /* value 可能是 bool 或 int */
        if (doc["value"].is<bool>())
        {
            parsed_value_bool = doc["value"].as<bool>() ? 1 : 0;
        }
        else
        {
            parsed_value_bool = doc["value"].as<int>() ? 1 : 0;
        }
    }

    if (doc.containsKey("mode"))
    {
        const char *m = doc["mode"];
        strncpy(parsed_mode_str, m, sizeof(parsed_mode_str) - 1);
        parsed_mode_str[sizeof(parsed_mode_str) - 1] = '\0';
    }

    if (doc.containsKey("temp"))
    {
        parsed_temp_thresh = doc["temp"];
    }

    if (doc.containsKey("light"))
    {
        parsed_light_thresh = doc["light"];
        parsed_light_thresh_lux = doc["light"].as<float>();
    }

    Serial.print("[协议] 解析指令: cmd=");
    Serial.print(parsed_cmd);
    Serial.print(" relay=");
    Serial.print(parsed_relay_num);
    Serial.print(" value=");
    Serial.print(parsed_value_bool);
    Serial.print(" mode=");
    Serial.println(parsed_mode_str);

    return 1;
}

const char* protocol_get_cmd(void)           { return parsed_cmd; }
int protocol_get_relay_num(void)             { return parsed_relay_num; }
uint8_t protocol_get_value_bool(void)        { return parsed_value_bool; }
const char* protocol_get_mode_str(void)      { return parsed_mode_str; }
float protocol_get_temp_threshold(void)      { return parsed_temp_thresh; }
uint32_t protocol_get_light_threshold(void)  { return parsed_light_thresh; }
float protocol_get_light_threshold_lux(void) { return parsed_light_thresh_lux; }

/* ---- 阈值读写 ---- */

void protocol_get_thresholds(float *temp_thresh, uint32_t *light_thresh)
{
    if (temp_thresh)   *temp_thresh   = g_temp_threshold;
    if (light_thresh)  *light_thresh  = g_light_threshold;
}

void protocol_set_thresholds(float temp_thresh, uint32_t light_thresh)
{
    g_temp_threshold  = temp_thresh;
    g_light_threshold = light_thresh;
}

void protocol_save_thresholds(void)
{
    Preferences prefs;
    prefs.begin("thresh", false);
    prefs.putFloat("temp_th", g_temp_threshold);
    prefs.putUInt("light_th", g_light_threshold);
    prefs.end();
    Serial.println("[协议] 阈值已保存到 Flash");
}

void protocol_load_thresholds(void)
{
    Preferences prefs;
    prefs.begin("thresh", true);

    float f = prefs.getFloat("temp_th", -999.0f);
    if (f > -900.0f) g_temp_threshold = f;

    uint32_t u = prefs.getUInt("light_th", 0);
    if (u > 0) g_light_threshold = u;

    prefs.end();

    Serial.print("[协议] 阈值: 温度高值=");
    Serial.print(g_temp_threshold);
    Serial.print("C, 光照低值=");
    Serial.print(g_light_threshold);
    Serial.println("mV");
}
