#ifndef __SENSOR_H
#define __SENSOR_H

#include "Arduino.h"

#define DS18B20_PIN 10
#define LIGHT_ADC_PIN 1
#define DS18B20_CONVERT_MS 750
#define DS18B20_READ_RETRY_COUNT 3

#define SENSOR_TEMP_OK 0
#define SENSOR_TEMP_NO_PRESENCE 1
#define SENSOR_TEMP_READ_RESET_FAIL 2
#define SENSOR_TEMP_CRC_FAIL 3

void sensor_init(void);
void sensor_task(void);
uint8_t sensor_temperature_ready(void);
float sensor_get_temperature_c(void);
uint8_t sensor_temperature_valid(void);
uint8_t sensor_temperature_error(void);
uint32_t sensor_get_light_mv(void);
float sensor_light_mv_to_lux(uint32_t light_mv);
uint32_t sensor_light_lux_to_mv(float lux);

#endif
