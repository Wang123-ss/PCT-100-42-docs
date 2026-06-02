#include "key.h"

static const uint8_t key_pins[KEY_COUNT] = {KEY1_PIN, KEY2_PIN};
static uint8_t key_stable_state[KEY_COUNT] = {KEY_RELEASED, KEY_RELEASED};
static uint8_t key_event[KEY_COUNT] = {KEY_EVENT_NONE, KEY_EVENT_NONE};
static uint8_t key_debounce_active[KEY_COUNT] = {0, 0};
static unsigned long key_debounce_start[KEY_COUNT] = {0, 0};
static unsigned long key_press_start[KEY_COUNT] = {0, 0};
static uint8_t key_long_reported[KEY_COUNT] = {0, 0};

void key_init(void)
{
    for (uint8_t i = 0; i < KEY_COUNT; i++)
    {
        pinMode(key_pins[i], INPUT_PULLDOWN);
        key_stable_state[i] = (digitalRead(key_pins[i]) == HIGH) ? KEY_PRESSED : KEY_RELEASED;
        key_event[i] = KEY_EVENT_NONE;
        key_debounce_active[i] = 0;
        key_press_start[i] = (key_stable_state[i] == KEY_PRESSED) ? millis() : 0;
        key_long_reported[i] = 0;
    }
}

void key_start_debounce(uint8_t key_id)
{
    if (key_id >= KEY_COUNT)
    {
        return;
    }

    if (key_debounce_active[key_id] == 0)
    {
        key_debounce_start[key_id] = millis();
        key_debounce_active[key_id] = 1;
    }
}

void key_task(void)
{
    unsigned long now = millis();

    for (uint8_t i = 0; i < KEY_COUNT; i++)
    {
        /* 轮询检测引脚变化 — 防止快速操作时中断丢失 */
        if (key_stable_state[i] == KEY_PRESSED && digitalRead(key_pins[i]) == LOW)
        {
            key_start_debounce(i);
        }
        else if (key_stable_state[i] == KEY_RELEASED && digitalRead(key_pins[i]) == HIGH)
        {
            key_start_debounce(i);
        }

        if (key_debounce_active[i] == 1 && millis() - key_debounce_start[i] >= KEY_DEBOUNCE_MS)
        {
            key_debounce_active[i] = 0;
            uint8_t current_state = (digitalRead(key_pins[i]) == HIGH) ? KEY_PRESSED : KEY_RELEASED;

            if (current_state != key_stable_state[i])
            {
                key_stable_state[i] = current_state;
                if (key_stable_state[i] == KEY_PRESSED)
                {
                    key_press_start[i] = now;
                    key_long_reported[i] = 0;
                }
                else
                {
                    if (key_long_reported[i] == 0)
                    {
                        key_event[i] = KEY_EVENT_SHORT_PRESS;
                    }
                    key_press_start[i] = 0;
                }
            }
        }

        if (i == KEY2_ID && key_stable_state[i] == KEY_PRESSED && key_long_reported[i] == 0)
        {
            if (now - key_press_start[i] >= KEY2_LONG_PRESS_MS)
            {
                key_event[i] = KEY_EVENT_LONG_PRESS;
                key_long_reported[i] = 1;
            }
        }
    }
}

uint8_t key_scan(uint8_t key_id)
{
    if (key_id >= KEY_COUNT)
    {
        return KEY_RELEASED;
    }

    key_task();
    if (key_event[key_id] == KEY_EVENT_SHORT_PRESS)
    {
        key_event[key_id] = KEY_EVENT_NONE;
        return KEY_PRESSED;
    }
    return KEY_RELEASED;
}

uint8_t key_get_event(uint8_t key_id)
{
    if (key_id >= KEY_COUNT)
    {
        return KEY_EVENT_NONE;
    }

    key_task();
    uint8_t event = key_event[key_id];
    key_event[key_id] = KEY_EVENT_NONE;
    return event;
}

uint8_t key_get_state(uint8_t key_id)
{
    if (key_id >= KEY_COUNT)
    {
        return KEY_RELEASED;
    }

    key_task();
    return key_stable_state[key_id];
}
