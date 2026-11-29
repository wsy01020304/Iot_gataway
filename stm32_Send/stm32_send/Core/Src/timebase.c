#include "timebase.h"
#include "tim.h"
uint16_t Timebase_Micros(void){return (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);} /* 读取已启动的 1 MHz TIM2，每计数一次为一微秒，16 位计数会回绕。 */
void Timebase_DelayUs(uint16_t us)
{
    uint16_t start=Timebase_Micros();uint32_t guard=(uint32_t)us*100U+200U; /* 以循环次数作为第二重保护，避免定时器停止后无限等待。 */
    while((uint16_t)(Timebase_Micros()-start)<us&&guard!=0U)--guard; /* 转为 16 位差值以兼容计数回绕；达到时长或保护次数即退出。 */
}
