#include "led.h"

static uint8_t led_state = LED_STATE_BOOT;
static uint8_t led_color_r = 0, led_color_g = 0, led_color_b = 0;
static uint8_t blink_phase = 0;
static unsigned long last_blink_ms = 0;

void led_set_color(uint8_t r, uint8_t g, uint8_t b)
{
    led_color_r = r;
    led_color_g = g;
    led_color_b = b;
    rgbLedWrite(LED_PIN, r, g, b);
}

void led_init(void)
{
    led_state = LED_STATE_BOOT;
    led_color_r = led_color_g = led_color_b = 0;
    blink_phase = 0;
    last_blink_ms = 0;

    /* 开机闪烁：红→绿→蓝→白，各 120ms */
    rgbLedWrite(LED_PIN, 128, 0, 0);    delay(120);
    rgbLedWrite(LED_PIN, 0, 128, 0);    delay(120);
    rgbLedWrite(LED_PIN, 0, 0, 128);    delay(120);
    rgbLedWrite(LED_PIN, 64, 64, 64);   delay(120);
    rgbLedWrite(LED_PIN, 0, 0, 0);
}

void led_set_state(uint8_t state)
{
    if (state == led_state) return;

    led_state = state;
    blink_phase = 0;
    last_blink_ms = millis();

    switch (state)
    {
        case LED_STATE_OFF:
            led_set_color(0, 0, 0);
            break;
        case LED_STATE_WIFI_CONNECTED:
            led_set_color(0, 16, 0);
            break;
        case LED_STATE_WIFI_DISCONNECTED:
            /* 立即亮红，后续由 led_task() 交替闪烁 */
            led_set_color(64, 0, 0);
            break;
        default:
            break;
    }
}

uint8_t led_get_state(void)
{
    return led_state;
}

void led_task(void)
{
    unsigned long now = millis();

    if (led_state != LED_STATE_WIFI_DISCONNECTED) return;

    /* 红色慢闪：500ms 亮 / 500ms 灭 */
    if (now - last_blink_ms >= 500)
    {
        last_blink_ms = now;
        blink_phase = !blink_phase;
        if (blink_phase)
        {
            led_set_color(64, 0, 0);
        }
        else
        {
            led_set_color(0, 0, 0);
        }
    }
}
