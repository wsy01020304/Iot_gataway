#ifndef OLED_H
#define OLED_H
#include <stdint.h>
int OLED_Init(void); /* 初始化并清屏，返回 1 为成功，0 为通信失败。 */
int OLED_WriteLine(uint8_t row, const char *text); /* Rows 0..3, padded to 16 columns. */ /* row 为 0～3，最多显示 16 个字符，不足部分补空格。 */
#endif
