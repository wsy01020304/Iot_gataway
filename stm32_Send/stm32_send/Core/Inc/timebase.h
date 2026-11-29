#ifndef TIMEBASE_H
#define TIMEBASE_H
#include <stdint.h>
uint16_t Timebase_Micros(void); /* 读取微秒计数，必须先初始化并启动 TIM2。 */
void Timebase_DelayUs(uint16_t us); /* 微秒级忙等待，带计数器异常保护。 */
#endif
