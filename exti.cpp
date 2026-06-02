#include "exti.h"
#include "key.h"

volatile uint8_t key1_int_flag = 0;
volatile uint8_t key2_int_flag = 0;

/**
 * @brief  外部中断初始化函数
 * @param  无
 * @retval 无
 */
void exti_init(void)
{
    key_init();
    attachInterrupt(digitalPinToInterrupt(KEY1_PIN), key1_isr, RISING);
    attachInterrupt(digitalPinToInterrupt(KEY2_PIN), key2_isr, RISING);
}

/**
 * @brief  按键中断服务函数（仅做标志位设置，不做耗时操作）
 * @param  无
 * @retval 无
 */
void IRAM_ATTR key1_isr(void)
{
    key1_int_flag = 1;
}

void IRAM_ATTR key2_isr(void)
{
    key2_int_flag = 1;
}
