#include "sx126x_hal.h"
#include "main.h"
#include "spi.h"
#include "timebase.h"
#include <string.h>
#define SPI_TIMEOUT_MS 20U /* 每次 HAL SPI 操作最多等待 20 毫秒。 */
static int ready(void)
{
    uint32_t start=HAL_GetTick(),guard=2000000U; /* 等待 BUSY 下降，同时加入循环保护以应对系统节拍停止。 */
    while(HAL_GPIO_ReadPin(LORA_BUSY_GPIO_Port,LORA_BUSY_Pin)==GPIO_PIN_SET){
        if((uint32_t)(HAL_GetTick()-start)>=100U||--guard==0U)return 0; /* 无线芯片忙超过 100 毫秒或达到保护次数即返回失败。 */
    }
    return 1;
}
static void select_radio(GPIO_PinState value){HAL_GPIO_WritePin(LORA_NSS_GPIO_Port,LORA_NSS_Pin,value);} /* 控制低电平有效的 NSS 片选信号。 */
static sx126x_hal_status_t transfer(const uint8_t *command,uint16_t command_length,const uint8_t *tx,uint8_t *rx,uint16_t length)
{
    HAL_StatusTypeDef status;select_radio(GPIO_PIN_SET); /* 事务开始先释放片选，确保总线处于空闲状态。 */
    if(!command||command_length==0U||!ready())return SX126X_HAL_STATUS_ERROR; /* 命令有效且 BUSY 已释放后才能开始 SPI 传输。 */
    select_radio(GPIO_PIN_RESET); /* 拉低 NSS，从命令到数据保持同一次片选事务。 */
    status=HAL_SPI_Transmit(&hspi1,(uint8_t*)command,command_length,SPI_TIMEOUT_MS); /* 先发送 SX1262 命令及地址等前缀字节。 */
    if(status==HAL_OK&&length!=0U){
        if(rx){memset(rx,0,length);status=HAL_SPI_Receive(&hspi1,rx,length,SPI_TIMEOUT_MS);} /* 读操作清空接收区，再通过 SPI 接收返回数据。 */
        else if(tx)status=HAL_SPI_Transmit(&hspi1,(uint8_t*)tx,length,SPI_TIMEOUT_MS); /* 写操作继续发送有效载荷。 */
        else status=HAL_ERROR;
    }
    select_radio(GPIO_PIN_SET);
    if(status!=HAL_OK||!ready())return SX126X_HAL_STATUS_ERROR; /* 释放片选后再次确认芯片完成命令，任一异常返回错误。 */
    return SX126X_HAL_STATUS_OK;
}
sx126x_hal_status_t sx126x_hal_write(const void *ctx,const uint8_t *cmd,uint16_t cmdlen,const uint8_t *data,uint16_t len)
{(void)ctx;return transfer(cmd,cmdlen,data,0,len);} /* 本工程只有一个无线模块，不使用上下文参数，转入统一写事务。 */
sx126x_hal_status_t sx126x_hal_read(const void *ctx,const uint8_t *cmd,uint16_t cmdlen,uint8_t *data,uint16_t len)
{(void)ctx;if(len!=0U&&!data)return SX126X_HAL_STATUS_ERROR;return transfer(cmd,cmdlen,0,data,len);} /* 有接收长度时必须提供有效缓冲区，随后执行统一读事务。 */
sx126x_hal_status_t sx126x_hal_reset(const void *ctx)
{
    (void)ctx;select_radio(GPIO_PIN_SET);HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port,LORA_RXEN_Pin,GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LORA_RESET_GPIO_Port,LORA_RESET_Pin,GPIO_PIN_RESET);HAL_Delay(1); /* RESET 拉低一毫秒触发硬件复位。 */
    HAL_GPIO_WritePin(LORA_RESET_GPIO_Port,LORA_RESET_Pin,GPIO_PIN_SET);HAL_Delay(10); /* 释放复位后等待十毫秒，再检查 BUSY。 */
    return ready()?SX126X_HAL_STATUS_OK:SX126X_HAL_STATUS_ERROR;
}
sx126x_hal_status_t sx126x_hal_wakeup(const void *ctx)
{
    (void)ctx;select_radio(GPIO_PIN_RESET);Timebase_DelayUs(200);select_radio(GPIO_PIN_SET); /* 拉低 NSS，从命令到数据保持同一次片选事务；通过短暂拉低 NSS 唤醒芯片，再等待芯片就绪。 */
    return ready()?SX126X_HAL_STATUS_OK:SX126X_HAL_STATUS_ERROR;
}
