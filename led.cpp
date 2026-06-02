#include "led.h"

static uint8_t led_state = 0;

void led_init(void)
{
    led_state = 0;
    rgbLedWrite(LED_PIN, 0, 0, 0);
}

void led_set(uint8_t on)
{
    led_state = on ? 1 : 0;
    if (led_state == 1)
    {
        rgbLedWrite(LED_PIN, 0, 32, 0);
    }
    else
    {
        rgbLedWrite(LED_PIN, 0, 0, 0);
    }
}

void led_toggle(void)
{
    led_set(!led_state);
}

uint8_t led_get_state(void)
{
    return led_state;
}
