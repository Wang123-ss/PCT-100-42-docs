#ifndef __RELAY_H
#define __RELAY_H

#include "Arduino.h"

#define USB1_POWER_PIN 6
#define USB2_POWER_PIN 7
#define LAMP_POWER_PIN USB1_POWER_PIN
#define FAN_POWER_PIN  USB2_POWER_PIN

#define USB1_POWER_ON()  digitalWrite(USB1_POWER_PIN, HIGH)
#define USB1_POWER_OFF() digitalWrite(USB1_POWER_PIN, LOW)
#define USB2_POWER_ON()  digitalWrite(USB2_POWER_PIN, HIGH)
#define USB2_POWER_OFF() digitalWrite(USB2_POWER_PIN, LOW)

void relay_init(void);
void usb_power_set(uint8_t on);
void usb_power_toggle(void);
uint8_t usb_power_get_state(void);
void usb_power_set_state(uint8_t state);
uint8_t usb_power_get_state_bits(void);
void lamp_power_set(uint8_t on);
void fan_power_set(uint8_t on);
uint8_t lamp_power_get_state(void);
uint8_t fan_power_get_state(void);

#endif
