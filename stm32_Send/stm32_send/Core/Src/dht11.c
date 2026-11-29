#include "dht11.h"
#include "main.h"
#include "timebase.h"
static int wait_level(GPIO_PinState level,uint16_t timeout)
{
    uint16_t start=Timebase_Micros();uint32_t guard=20000U; /* 同时使用微秒超时和循环次数保护，防止传感器或定时器异常时卡死。 */
    while(HAL_GPIO_ReadPin(DHT11_GPIO_Port,DHT11_Pin)!=level){
        if((uint16_t)(Timebase_Micros()-start)>=timeout||--guard==0U)return 0;
    }
    return 1;
}
DHT11Status DHT11_Decode(const uint8_t b[5],DHT11Reading *r)
{
    if(!b||!r)return DHT11_RANGE;
    if((uint8_t)(b[0]+b[1]+b[2]+b[3])!=b[4])return DHT11_CHECKSUM; /* 前四字节之和的低八位应等于第五字节校验和。 */
    if(b[0]>100U||b[1]>9U||b[2]>50U||b[3]>9U)return DHT11_RANGE; /* 检查湿度、温度及小数位是否在当前 DHT11 解码范围内。 */
    r->humidity_x10=(uint16_t)((uint16_t)b[0]*10U+b[1]); /* 以整数保存湿度的十分之一百分数，避免浮点计算。 */
    r->temperature_x10=(int16_t)((uint16_t)b[2]*10U+b[3]); /* 以整数保存温度的十分之一摄氏度。 */
    if(r->humidity_x10>1000U)return DHT11_RANGE;
    return DHT11_OK;
}
DHT11Status DHT11_Read(DHT11Reading *r)
{
    uint8_t bytes[5]={0};uint32_t mask=__get_PRIMASK();unsigned bit; /* 读取共五字节；保存原中断屏蔽状态，退出时恢复。 */
    DHT11Status result=DHT11_TIMEOUT;uint16_t start;
    if(!r||mask!=0U)return DHT11_TIMEOUT; /* HAL_Delay requires enabled SysTick. */ /* HAL_Delay 依赖系统节拍，因此不能在已关闭中断时启动采集。 */
    HAL_GPIO_WritePin(DHT11_GPIO_Port,DHT11_Pin,GPIO_PIN_RESET);
    HAL_Delay(20); /* Interrupts remain enabled during the 20ms start pulse. */ /* 主机先拉低数据线 20 毫秒发起读取，此阶段允许中断。 */
    __disable_irq(); /* 仅在接收微秒脉冲期间屏蔽中断，降低脉宽测量误差。 */
    HAL_GPIO_WritePin(DHT11_GPIO_Port,DHT11_Pin,GPIO_PIN_SET);
    Timebase_DelayUs(30); /* 释放开漏数据线后短暂等待传感器响应。 */
    if(!wait_level(GPIO_PIN_RESET,100)||!wait_level(GPIO_PIN_SET,110)||!wait_level(GPIO_PIN_RESET,110))goto done; /* 依次等待响应低电平、高电平以及第一位前的低电平。 */
    for(bit=0;bit<40U;++bit){ /* 按高位优先接收 40 位：湿度两字节、温度两字节、校验一字节。 */
        if(!wait_level(GPIO_PIN_SET,80))goto done;
        start=Timebase_Micros();
        if(!wait_level(GPIO_PIN_RESET,110))goto done;
        bytes[bit/8U]=(uint8_t)((bytes[bit/8U]<<1)|((uint16_t)(Timebase_Micros()-start)>45U?1U:0U)); /* 用高电平持续时间区分 0 和 1，阈值为 45 微秒。 */
    }
    result=DHT11_Decode(bytes,r); /* 接收完成后统一验证校验和并转换为温湿度读数。 */
done:
    HAL_GPIO_WritePin(DHT11_GPIO_Port,DHT11_Pin,GPIO_PIN_SET);
    __set_PRIMASK(mask); /* 无论正常结束还是超时退出，都恢复原中断状态。 */
    return result;
}
