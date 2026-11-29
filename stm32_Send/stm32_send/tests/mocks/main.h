#ifndef TEST_MAIN_H
#define TEST_MAIN_H
#include <stdint.h>
typedef uint16_t GPIO_PinState;
#define GPIO_PIN_RESET 0U
#define GPIO_PIN_SET 1U
#define DHT11_GPIO_Port ((void*)1)
#define DHT11_Pin 1U
#define OLED_SCL_GPIO_Port ((void*)2)
#define OLED_SDA_GPIO_Port ((void*)2)
#define OLED_SCL_Pin 8U
#define OLED_SDA_Pin 9U
#define LORA_NSS_GPIO_Port ((void*)3)
#define LORA_NSS_Pin 4U
#define LORA_BUSY_GPIO_Port ((void*)4)
#define LORA_BUSY_Pin 0U
#define LORA_RESET_GPIO_Port ((void*)4)
#define LORA_RESET_Pin 1U
#define LORA_RXEN_GPIO_Port ((void*)4)
#define LORA_RXEN_Pin 11U
void HAL_GPIO_WritePin(void *port,uint16_t pin,GPIO_PinState value);
GPIO_PinState HAL_GPIO_ReadPin(void *port,uint16_t pin);
void HAL_Delay(uint32_t ms);
uint32_t HAL_GetTick(void);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t value);
#endif
