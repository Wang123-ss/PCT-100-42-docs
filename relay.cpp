#include "relay.h"

static uint8_t usb1_power_state = LOW;
static uint8_t usb2_power_state = LOW;

void relay_init(void)
{
    pinMode(USB1_POWER_PIN, OUTPUT);
    pinMode(USB2_POWER_PIN, OUTPUT);
    USB1_POWER_OFF();
    USB2_POWER_OFF();
}

void usb_power_set(uint8_t on)
{
    usb1_power_state = on ? HIGH : LOW;
    usb2_power_state = on ? HIGH : LOW;
    digitalWrite(USB1_POWER_PIN, usb1_power_state);
    digitalWrite(USB2_POWER_PIN, usb2_power_state);
}

void usb_power_toggle(void)
{
    usb_power_set(usb1_power_state == LOW);
}

uint8_t usb_power_get_state(void)
{
    return usb1_power_state == HIGH;
}

void usb_power_set_state(uint8_t state)
{
    state &= 0x03;
    usb1_power_state = (state & 0x01) ? HIGH : LOW;
    usb2_power_state = (state & 0x02) ? HIGH : LOW;
    digitalWrite(USB1_POWER_PIN, usb1_power_state);
    digitalWrite(USB2_POWER_PIN, usb2_power_state);
}

uint8_t usb_power_get_state_bits(void)
{
    uint8_t state = 0;
    if (usb1_power_state == HIGH)
    {
        state |= 0x01;
    }
    if (usb2_power_state == HIGH)
    {
        state |= 0x02;
    }
    return state;
}

void lamp_power_set(uint8_t on)
{
    usb1_power_state = on ? HIGH : LOW;
    digitalWrite(LAMP_POWER_PIN, usb1_power_state);
}

void fan_power_set(uint8_t on)
{
    usb2_power_state = on ? HIGH : LOW;
    digitalWrite(FAN_POWER_PIN, usb2_power_state);
}

uint8_t lamp_power_get_state(void)
{
    return usb1_power_state == HIGH;
}

uint8_t fan_power_get_state(void)
{
    return usb2_power_state == HIGH;
}
