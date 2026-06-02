#ifndef __KEY_H
#define __KEY_H

#include "Arduino.h"

#define KEY1_PIN 20
#define KEY2_PIN 21
#define KEY_COUNT 2

#define KEY_PRESSED  1
#define KEY_RELEASED 0
#define KEY_DEBOUNCE_MS 10
#define KEY2_LONG_PRESS_MS 1500

#define KEY_EVENT_NONE        0
#define KEY_EVENT_SHORT_PRESS 1
#define KEY_EVENT_LONG_PRESS  2

#define KEY1_ID 0
#define KEY2_ID 1

void key_init(void);
uint8_t key_scan(uint8_t key_id);
uint8_t key_get_event(uint8_t key_id);
uint8_t key_get_state(uint8_t key_id);
void key_start_debounce(uint8_t key_id);
void key_task(void);

#endif
