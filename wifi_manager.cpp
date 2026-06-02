#include "wifi_manager.h"
#include <WiFi.h>
#include <Preferences.h>
#include "led.h"

/* 状态机阶段 */
enum {
    PHASE_IDLE,
    PHASE_SCANNING,
    PHASE_SELECTING,
    PHASE_GETTING_PASS,
    PHASE_CONNECTING,
};

static char saved_ssid[33];
static char saved_pass[65];
static char ip_str[16];
static uint8_t connected = 0;
static uint8_t has_credentials = 0;
static unsigned long last_reconnect_ms = 0;

static uint8_t phase = PHASE_IDLE;
static unsigned long connect_start_ms = 0;
static char serial_buf[65];
static uint8_t serial_idx = 0;
static String pending_ssid;
static String pending_pass;
static int scan_count = 0;

/* ---- 内部辅助 ---- */

static void wifi_event_handler(WiFiEvent_t event)
{
    switch (event)
    {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            strncpy(ip_str, WiFi.localIP().toString().c_str(), sizeof(ip_str) - 1);
            ip_str[sizeof(ip_str) - 1] = '\0';
            connected = 1;
            led_set_state(LED_STATE_WIFI_CONNECTED);
            Serial.print("WiFi已连接，IP: ");
            Serial.println(ip_str);
            Serial.println("串口命令: delete - 删除已记忆的WiFi凭据, scan - 重新扫描选网");
            break;

        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            connected = 0;
            ip_str[0] = '\0';
            led_set_state(LED_STATE_WIFI_DISCONNECTED);
            Serial.println("WiFi已断开");
            break;

        default:
            break;
    }
}

static void load_credentials(void)
{
    Preferences prefs;
    prefs.begin("wifi", true);
    String ssid = prefs.getString("ssid", "");
    String pass = prefs.getString("pass", "");
    if (ssid.length() > 0)
    {
        strncpy(saved_ssid, ssid.c_str(), sizeof(saved_ssid) - 1);
        saved_ssid[sizeof(saved_ssid) - 1] = '\0';
        strncpy(saved_pass, pass.c_str(), sizeof(saved_pass) - 1);
        saved_pass[sizeof(saved_pass) - 1] = '\0';
        has_credentials = 1;
    }
    prefs.end();
}

static void save_credentials(const char *ssid, const char *pass)
{
    Preferences prefs;
    prefs.begin("wifi", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
    prefs.end();
    strncpy(saved_ssid, ssid, sizeof(saved_ssid) - 1);
    saved_ssid[sizeof(saved_ssid) - 1] = '\0';
    strncpy(saved_pass, pass, sizeof(saved_pass) - 1);
    saved_pass[sizeof(saved_pass) - 1] = '\0';
    has_credentials = 1;
}

static void forget_credentials(void)
{
    Preferences prefs;
    prefs.begin("wifi", false);
    prefs.clear();
    prefs.end();
    saved_ssid[0] = '\0';
    saved_pass[0] = '\0';
    has_credentials = 0;
    WiFi.disconnect(true);
    connected = 0;
    ip_str[0] = '\0';
    phase = PHASE_IDLE;
    led_set_state(LED_STATE_WIFI_DISCONNECTED);
    Serial.println("已清除WiFi凭据");
}

static void start_connect(const char *ssid, const char *pass)
{
    WiFi.disconnect();
    delay(50);
    WiFi.begin(ssid, pass);
    phase = PHASE_CONNECTING;
    connect_start_ms = millis();
}

static void start_scan(void)
{
    WiFi.scanDelete();
    WiFi.scanNetworks(true);  /* 异步扫描 */
    phase = PHASE_SCANNING;
    Serial.println("正在扫描WiFi网络...");
}

static void print_scan_list(void)
{
    scan_count = WiFi.scanComplete();
    if (scan_count <= 0)
    {
        Serial.println("未发现WiFi网络");
        phase = PHASE_IDLE;
        last_reconnect_ms = millis();
        return;
    }

    Serial.println("发现的WiFi网络:");
    for (int i = 0; i < scan_count; i++)
    {
        Serial.print(i + 1);
        Serial.print(". ");
        Serial.print(WiFi.SSID(i));
        Serial.print(" (");
        Serial.print(WiFi.RSSI(i));
        Serial.print("dBm) ");
        Serial.println(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "[开放]" : "[加密]");
    }
    Serial.print("请选择WiFi (1-");
    Serial.print(scan_count);
    Serial.println(", r-刷新):");
    phase = PHASE_SELECTING;
}

static void handle_select(const char *input)
{
    if (input[0] == 'r' || input[0] == 'R')
    {
        WiFi.scanDelete();
        Serial.println("--- 刷新 ---");
        start_scan();
        return;
    }

    int choice = atoi(input);
    if (choice < 1 || choice > scan_count)
    {
        Serial.println("选择无效，请重新选择:");
        return;
    }

    pending_ssid = WiFi.SSID(choice - 1);
    WiFi.scanDelete();
    Serial.print("已选择: ");
    Serial.println(pending_ssid);
    Serial.println("请输入密码 (开放网络直接回车):");
    phase = PHASE_GETTING_PASS;
}

static void handle_password(const char *input)
{
    pending_pass = String(input);
    pending_pass.trim();

    Serial.print("正在连接 ");
    Serial.print(pending_ssid);
    Serial.print(" ...");
    start_connect(pending_ssid.c_str(), pending_pass.c_str());
}

static void process_serial_line(const char *line)
{
    String cmd = String(line);
    cmd.trim();
    cmd.toLowerCase();

    if (cmd == "delete")
    {
        forget_credentials();
        return;
    }

    if (cmd == "scan")
    {
        WiFi.disconnect(true);
        connected = 0;
        ip_str[0] = '\0';
        led_set_state(LED_STATE_WIFI_DISCONNECTED);
        start_scan();
        return;
    }

    if (phase == PHASE_SELECTING)
    {
        handle_select(line);
        return;
    }

    if (phase == PHASE_GETTING_PASS)
    {
        handle_password(line);
        return;
    }

    if (cmd.length() > 0)
    {
        Serial.print("未知命令: ");
        Serial.println(cmd);
        Serial.println("可用命令: delete - 删除已记忆的WiFi凭据, scan - 重新扫描选网");
    }
}

/* ---- 公开接口 ---- */

void wifi_manager_init(void)
{
    ip_str[0] = '\0';
    connected = 0;
    phase = PHASE_IDLE;
    serial_idx = 0;

    WiFi.mode(WIFI_STA);
    WiFi.onEvent(wifi_event_handler);
    load_credentials();

    if (has_credentials)
    {
        Serial.print("正在连接WiFi: ");
        Serial.print(saved_ssid);
        Serial.print(" ...");
        start_connect(saved_ssid, saved_pass);
    }
    else
    {
        Serial.println("无WiFi凭据，进入扫描选网模式");
        start_scan();
    }
}

void wifi_manager_task(void)
{
    unsigned long now = millis();

    /* 串口输入收集（非阻塞） */
    while (Serial.available())
    {
        char c = Serial.read();
        if (c == '\n' || c == '\r')
        {
            if (serial_idx > 0)
            {
                serial_buf[serial_idx] = '\0';
                process_serial_line(serial_buf);
                serial_idx = 0;
            }
        }
        else if (serial_idx < (int)sizeof(serial_buf) - 1 && c >= ' ' && c <= '~')
        {
            serial_buf[serial_idx++] = c;
        }
    }

    /* 状态机 */
    switch (phase)
    {
        case PHASE_SCANNING:
            if (WiFi.scanComplete() >= 0)
            {
                print_scan_list();
            }
            break;

        case PHASE_CONNECTING:
            if (WiFi.status() == WL_CONNECTED)
            {
                phase = PHASE_IDLE;
                if (pending_ssid.length() > 0)
                {
                    Serial.println("\n连接成功!");
                    save_credentials(pending_ssid.c_str(), pending_pass.c_str());
                    pending_ssid = "";
                    pending_pass = "";
                }
                else
                {
                    Serial.println("连接成功!");
                }
            }
            else if (now - connect_start_ms >= WIFI_CONNECT_TIMEOUT_MS)
            {
                Serial.println("\n连接失败，切换为扫描选网模式");
                pending_ssid = "";
                pending_pass = "";
                phase = PHASE_IDLE;
                if (has_credentials)
                {
                    /* 凭据连接失败，清除旧凭据并扫描 */
                    has_credentials = 0;
                }
                start_scan();
            }
            break;

        case PHASE_IDLE:
            /* 断网重连 */
            if (!connected && has_credentials && now - last_reconnect_ms >= WIFI_RECONNECT_MS)
            {
                last_reconnect_ms = now;
                Serial.print("尝试重连WiFi: ");
                Serial.print(saved_ssid);
                Serial.print(" ...");
                start_connect(saved_ssid, saved_pass);
            }
            else if (!connected && !has_credentials && now - last_reconnect_ms >= 60000)
            {
                last_reconnect_ms = now;
                start_scan();
            }
            break;

        default:
            break;
    }
}

uint8_t wifi_is_connected(void)
{
    return connected;
}

uint8_t wifi_is_interactive(void)
{
    return (phase == PHASE_SELECTING || phase == PHASE_GETTING_PASS);
}

const char* wifi_get_ip_str(void)
{
    return ip_str;
}
