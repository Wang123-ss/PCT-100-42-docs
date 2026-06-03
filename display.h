#ifndef __DISPLAY_H
#define __DISPLAY_H

#include "Arduino.h"

#define I2C_SDA 4
#define I2C_SCL 5

void display_init(void);
void display_boot_screen(const char *status);
void display_update(float temperature_c, uint8_t temp_valid,
                    float light_lux, float light_threshold_lx,
                    float temp_threshold_c,
                    uint8_t main_on, uint8_t lamp_on,
                    uint8_t fan_on, uint8_t auto_mode,
                    uint8_t wifi_connected, const char *wifi_ip,
                    uint8_t mqtt_connected);

#endif
