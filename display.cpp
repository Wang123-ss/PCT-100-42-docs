#include "display.h"
#include <U8g2lib.h>
#include <Wire.h>

/* SH1106 128x64 OLED，硬件 I2C（DMA 传输，不阻塞 CPU） */
static U8G2_SH1106_128X64_VCOMH0_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

void display_init(void)
{
    Wire.begin(I2C_SDA, I2C_SCL);
    u8g2.begin();
    u8g2.setContrast(0x60);
    u8g2.setPowerSave(0);
    u8g2.enableUTF8Print();
    u8g2.setFont(u8g2_font_wqy12_t_gb2312);
}

void display_boot_screen(const char *status)
{
    u8g2.clearBuffer();

    u8g2.setCursor(0, 20);
    u8g2.print("PCT-100 V1.3");

    u8g2.setCursor(0, 44);
    u8g2.print(status != NULL ? status : "启动中...");

    u8g2.sendBuffer();
}

void display_update(float temperature_c, uint8_t temp_valid,
                    float light_lux, float light_threshold_lx,
                    float temp_threshold_c,
                    uint8_t main_on, uint8_t lamp_on,
                    uint8_t fan_on, uint8_t auto_mode,
                    uint8_t wifi_connected, const char *wifi_ip)
{
    char buf[16];

    u8g2.clearBuffer();

    /* 第一行：模式 + 总闸 */
    u8g2.setCursor(0, 12);
    u8g2.print("模式:");
    u8g2.print(auto_mode ? "自动" : "手动");
    u8g2.setCursor(72, 12);
    u8g2.print("总闸:");
    u8g2.print(main_on ? "ON" : "OFF");

    /* 第二行：光照 lux + 阈值 */
    u8g2.setCursor(0, 24);
    u8g2.print("光照:");
    dtostrf(light_lux, 5, 1, buf);
    u8g2.print(buf);
    u8g2.print("/");
    dtostrf(light_threshold_lx, 4, 1, buf);
    u8g2.print(buf);
    u8g2.print("lx");

    /* 第三行：温度 + 动态阈值 */
    u8g2.setCursor(0, 36);
    u8g2.print("温度:");
    if (temp_valid)
    {
        dtostrf(temperature_c, 4, 1, buf);
        u8g2.print(buf);
    }
    else
    {
        u8g2.print("--.-");
    }
    u8g2.print("/");
    dtostrf(temp_threshold_c, 4, 1, buf);
    u8g2.print(buf);
    u8g2.print("\260C");

    /* 第四行：灯光 + 风扇 */
    u8g2.setCursor(0, 48);
    u8g2.print("灯光:");
    u8g2.print(lamp_on ? "ON" : "OFF");
    u8g2.setCursor(72, 48);
    u8g2.print("风扇:");
    u8g2.print(fan_on ? "ON" : "OFF");

    /* 第五行：WiFi 状态 */
    u8g2.setCursor(0, 60);
    u8g2.print("WiFi:");
    if (wifi_connected && wifi_ip != NULL && wifi_ip[0] != '\0')
    {
        u8g2.print(wifi_ip);
    }
    else
    {
        u8g2.print("未连接");
    }

    u8g2.sendBuffer();
}
