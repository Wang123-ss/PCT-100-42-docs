#ifndef __EXTI_H
#define __EXTI_H

#include "Arduino.h"

/* 函数声明 */
void exti_init(void);
void IRAM_ATTR key1_isr(void);
void IRAM_ATTR key2_isr(void);
extern volatile uint8_t key1_int_flag;
extern volatile uint8_t key2_int_flag;

#endif
