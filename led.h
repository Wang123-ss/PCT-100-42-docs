#ifndef __LED_H
#define __LED_H

#include "Arduino.h"

#define LED_PIN 0

#define LED(x)         led_set(x)
#define LED_TOGGLE()   led_toggle()

void led_init(void);
void led_set(uint8_t on);
void led_toggle(void);
uint8_t led_get_state(void);

#endif
