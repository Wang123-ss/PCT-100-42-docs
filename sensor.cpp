#include "sensor.h"

static float temperature_c = 0.0f;
static uint8_t temperature_valid = 0;
static uint8_t temperature_error = SENSOR_TEMP_OK;
static uint8_t conversion_active = 0;
static unsigned long conversion_start = 0;
static uint32_t light_mv = 0;

static void onewire_drive_low(void)
{
    digitalWrite(DS18B20_PIN, LOW);
}

static void onewire_release(void)
{
    digitalWrite(DS18B20_PIN, HIGH);
}

static void onewire_write_bit(uint8_t bit_value)
{
    noInterrupts();
    onewire_drive_low();
    if (bit_value)
    {
        delayMicroseconds(6);
        onewire_release();
        delayMicroseconds(64);
    }
    else
    {
        delayMicroseconds(60);
        onewire_release();
        delayMicroseconds(10);
    }
    interrupts();
}

static uint8_t onewire_read_bit(void)
{
    uint8_t bit_value;
    noInterrupts();
    onewire_drive_low();
    delayMicroseconds(3);
    onewire_release();
    delayMicroseconds(10);
    bit_value = digitalRead(DS18B20_PIN);
    delayMicroseconds(55);
    interrupts();
    return bit_value;
}

static uint8_t onewire_reset(void)
{
    uint8_t presence;
    noInterrupts();
    onewire_drive_low();
    delayMicroseconds(480);
    onewire_release();
    delayMicroseconds(70);
    presence = (digitalRead(DS18B20_PIN) == LOW);
    delayMicroseconds(410);
    interrupts();
    return presence;
}

static void onewire_write_byte(uint8_t data)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        onewire_write_bit(data & 0x01);
        data >>= 1;
    }
}

static uint8_t onewire_read_byte(void)
{
    uint8_t data = 0;
    for (uint8_t i = 0; i < 8; i++)
    {
        data >>= 1;
        if (onewire_read_bit())
        {
            data |= 0x80;
        }
    }
    return data;
}

static uint8_t ds18b20_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++)
    {
        uint8_t inbyte = data[i];
        for (uint8_t j = 0; j < 8; j++)
        {
            uint8_t mix = (crc ^ inbyte) & 0x01;
            crc >>= 1;
            if (mix)
            {
                crc ^= 0x8C;
            }
            inbyte >>= 1;
        }
    }
    return crc;
}

static uint8_t ds18b20_start_conversion(void)
{
    if (!onewire_reset())
    {
        temperature_error = SENSOR_TEMP_NO_PRESENCE;
        temperature_valid = 0;
        return 0;
    }
    onewire_write_byte(0xCC);
    onewire_write_byte(0x44);
    return 1;
}

static uint8_t ds18b20_read_temperature(float *value)
{
    uint8_t scratchpad[9];

    for (uint8_t retry = 0; retry < DS18B20_READ_RETRY_COUNT; retry++)
    {
        if (!onewire_reset())
        {
            temperature_error = SENSOR_TEMP_READ_RESET_FAIL;
            return 0;
        }

        onewire_write_byte(0xCC);
        onewire_write_byte(0xBE);
        for (uint8_t i = 0; i < 9; i++)
        {
            scratchpad[i] = onewire_read_byte();
        }

        if (ds18b20_crc8(scratchpad, 8) == scratchpad[8])
        {
            int16_t raw = (int16_t)((scratchpad[1] << 8) | scratchpad[0]);
            *value = raw / 16.0f;
            temperature_error = SENSOR_TEMP_OK;
            return 1;
        }
    }

    temperature_error = SENSOR_TEMP_CRC_FAIL;
    return 0;
}

void sensor_init(void)
{
    digitalWrite(DS18B20_PIN, HIGH);
    pinMode(DS18B20_PIN, OUTPUT_OPEN_DRAIN);
    onewire_release();

    /* ADC 初始化：12位分辨率(0~4095)，11dB衰减(实测0~3100mV) */
#ifdef ESP32
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
#endif
    pinMode(LIGHT_ADC_PIN, INPUT);
#ifdef ESP32
    light_mv = analogReadMilliVolts(LIGHT_ADC_PIN);
#else
    light_mv = (uint32_t)analogRead(LIGHT_ADC_PIN) * 5000UL / 1024UL;
#endif

    conversion_active = ds18b20_start_conversion();
    conversion_start = millis();
}

void sensor_task(void)
{
#ifdef ESP32
    light_mv = analogReadMilliVolts(LIGHT_ADC_PIN);
#else
    light_mv = (uint32_t)analogRead(LIGHT_ADC_PIN) * 5000UL / 1024UL;
#endif

    if (conversion_active == 0)
    {
        conversion_active = ds18b20_start_conversion();
        conversion_start = millis();
        return;
    }

    if (millis() - conversion_start < DS18B20_CONVERT_MS)
    {
        return;
    }

    temperature_valid = ds18b20_read_temperature(&temperature_c);
    conversion_active = ds18b20_start_conversion();
    conversion_start = millis();
}

uint8_t sensor_temperature_ready(void)
{
    return temperature_valid;
}

float sensor_get_temperature_c(void)
{
    return temperature_c;
}

uint8_t sensor_temperature_valid(void)
{
    return temperature_valid;
}

uint8_t sensor_temperature_error(void)
{
    return temperature_error;
}

uint32_t sensor_get_light_mv(void)
{
    return light_mv;
}

/*
 * mV → lux 近似换算
 *
 *   1. mV → raw ADC (12-bit, 11dB衰减实测 0~3100mV)
 *   2. 反相: 暗→0, 亮→4095
 *   3. lux = (反相值)² / 30000
 */
float sensor_light_mv_to_lux(uint32_t light_mv)
{
    uint16_t raw  = (uint32_t)light_mv * 4095 / 3100;
    uint16_t inv  = 4095 - raw;           /* 暗→0, 亮→4095 */
    uint32_t sq   = (uint32_t)inv * inv;

    return (float)sq / 30000.0f;
}

/* lux → mV 反向换算 */
uint32_t sensor_light_lux_to_mv(float lux)
{
    if (lux <= 0.0f) return 3100;  /* 最暗 → 最高 mV */
    uint32_t sq = (uint32_t)(lux * 30000.0f);
    uint16_t inv = (uint16_t)sqrt(sq);
    if (inv > 4095) inv = 4095;
    uint16_t raw = 4095 - inv;
    return (uint32_t)raw * 3100 / 4095;
}
