#include "wifi_manager.h"
#include <WiFi.h>
#include <Preferences.h>

static char saved_ssid[33];
static char saved_pass[65];
static char ip_str[16];
static uint8_t connected = 0;
static uint8_t has_credentials = 0;
static unsigned long last_reconnect_ms = 0;

static void wifi_event_handler(WiFiEvent_t event)
{
    switch (event)
    {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            strncpy(ip_str, WiFi.localIP().toString().c_str(), sizeof(ip_str) - 1);
            ip_str[sizeof(ip_str) - 1] = '\0';
            connected = 1;
            Serial.print("WiFi已连接，IP: ");
            Serial.println(ip_str);
            Serial.println("串口命令: delete - 删除已记忆的WiFi凭据, scan - 重新扫描选网");
            break;

        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            connected = 0;
            ip_str[0] = '\0';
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
    Serial.println("已清除WiFi凭据，下次启动将进入扫描选网模式");
}

static int connect_with_timeout(const char *ssid, const char *pass, unsigned long timeout_ms)
{
    WiFi.begin(ssid, pass);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeout_ms)
    {
        delay(500);
        Serial.print(".");
    }
    Serial.println();
    return WiFi.status() == WL_CONNECTED;
}

static void serial_scan_and_connect(void)
{
    while (1)
    {
        Serial.println("正在扫描WiFi网络...");
        int n = WiFi.scanNetworks();
        if (n <= 0)
        {
            Serial.println("未发现WiFi网络，60s后重试");
            return;
        }

        Serial.println("发现的WiFi网络:");
        for (int i = 0; i < n; i++)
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
        Serial.print(n);
        Serial.println(", r-刷新):");

        while (!Serial.available()) { delay(100); }
        String input = Serial.readStringUntil('\n');
        input.trim();

        if (input == "r" || input == "R")
        {
            WiFi.scanDelete();
            Serial.println("--- 刷新 ---");
            continue;
        }

        int choice = input.toInt();
        if (choice < 1 || choice > n)
        {
            Serial.println("选择无效，请重新选择");
            WiFi.scanDelete();
            continue;
        }

        String chosen_ssid = WiFi.SSID(choice - 1);

        Serial.print("已选择: ");
        Serial.println(chosen_ssid);
        Serial.println("请输入密码 (开放网络直接回车):");

        while (!Serial.available()) { delay(100); }
        String password = Serial.readStringUntil('\n');
        password.trim();

        Serial.print("正在连接 ");
        Serial.print(chosen_ssid);
        Serial.print(" ...");

        if (connect_with_timeout(chosen_ssid.c_str(), password.c_str(), WIFI_CONNECT_TIMEOUT_MS))
        {
            Serial.println("\n连接成功!");
            save_credentials(chosen_ssid.c_str(), password.c_str());
        }
        else
        {
            Serial.println("\n连接失败，请检查密码");
        }

        WiFi.scanDelete();
        return;
    }
}

void wifi_manager_init(void)
{
    ip_str[0] = '\0';
    connected = 0;

    WiFi.mode(WIFI_STA);
    WiFi.onEvent(wifi_event_handler);

    load_credentials();

    if (has_credentials)
    {
        Serial.print("正在连接WiFi: ");
        Serial.print(saved_ssid);
        Serial.print(" ...");

        if (connect_with_timeout(saved_ssid, saved_pass, WIFI_CONNECT_TIMEOUT_MS))
        {
            Serial.println("连接成功!");
        }
        else
        {
            Serial.println("连接失败，切换为扫描选网模式");
            delay(1000);
            serial_scan_and_connect();
        }
    }
    else
    {
        Serial.println("无WiFi凭据，进入扫描选网模式");
        serial_scan_and_connect();
    }
}

void wifi_manager_task(void)
{
    /* 串口命令 */
    if (Serial.available())
    {
        String cmd = Serial.readStringUntil('\n');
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
            serial_scan_and_connect();
            return;
        }
        if (cmd.length() > 0)
        {
            Serial.print("未知命令: ");
            Serial.println(cmd);
            Serial.println("可用命令: delete - 删除已记忆的WiFi凭据, scan - 重新扫描选网");
        }
    }

    unsigned long now = millis();

    if (!connected && has_credentials && now - last_reconnect_ms >= WIFI_RECONNECT_MS)
    {
        last_reconnect_ms = now;
        Serial.print("尝试重连WiFi: ");
        Serial.print(saved_ssid);
        Serial.print(" ...");
        if (connect_with_timeout(saved_ssid, saved_pass, WIFI_CONNECT_TIMEOUT_MS))
        {
            Serial.println("重连成功!");
        }
        else
        {
            Serial.println("重连失败");
        }
    }
    else if (!connected && !has_credentials && now - last_reconnect_ms >= 60000)
    {
        last_reconnect_ms = now;
        serial_scan_and_connect();
    }
}

uint8_t wifi_is_connected(void)
{
    return connected;
}

const char* wifi_get_ip_str(void)
{
    return ip_str;
}
