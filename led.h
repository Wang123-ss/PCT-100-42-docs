#ifndef __LED_H
#define __LED_H

#include "Arduino.h"

#define LED_PIN 0

/* 预定义颜色 {R, G, B} */
#define LED_COLOR_OFF   {0, 0, 0}
#define LED_COLOR_RED   {128, 0, 0}
#define LED_COLOR_GREEN {0, 128, 0}
#define LED_COLOR_BLUE  {0, 0, 128}
#define LED_COLOR_WHITE {64, 64, 64}
#define LED_COLOR_YELLOW {128, 64, 0}
#define LED_COLOR_CYAN  {0, 128, 128}
#define LED_COLOR_MAGENTA {128, 0, 128}

/* LED 工作状态 */
#define LED_STATE_OFF              0
#define LED_STATE_BOOT             1
#define LED_STATE_WIFI_CONNECTED   2
#define LED_STATE_WIFI_DISCONNECTED 3

void led_init(void);
void led_set_color(uint8_t r, uint8_t g, uint8_t b);
void led_set_state(uint8_t state);
uint8_t led_get_state(void);
void led_task(void);

#endif
