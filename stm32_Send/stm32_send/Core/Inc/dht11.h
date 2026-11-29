#ifndef DHT11_H
#define DHT11_H
#include <stdint.h>
typedef struct { int16_t temperature_x10; uint16_t humidity_x10; } DHT11Reading; /* 温度及湿度均扩大十倍保存，业务层无需浮点运算。 */
typedef enum { DHT11_OK=0, DHT11_TIMEOUT, DHT11_CHECKSUM, DHT11_RANGE } DHT11Status; /* 返回状态依次为成功、通信超时、校验错误和读数越界。 */
DHT11Status DHT11_Decode(const uint8_t bytes[5], DHT11Reading *reading); /* 校验已接收的五字节并转换为温湿度。 */
DHT11Status DHT11_Read(DHT11Reading *reading); /* 完成起始脉冲、响应检测、40 位读取和校验。 */
#endif
