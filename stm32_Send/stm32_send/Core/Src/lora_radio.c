#include "lora_radio.h"
#include "main.h"
#include "app_config.h"
#include "sx126x.h"
#include "sx126x_regs.h"
#include "ack_session.h"
static volatile uint8_t irq_pending; /* 中断只置标志，SPI 访问放在主循环；volatile 避免编译器缓存。 */
static uint8_t rx_active; /* 记录是否启动了定时接收，以决定退出时是否执行芯片清理。 */
static uint32_t last_poll;
static void rx_enable(int enabled){HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port,LORA_RXEN_Pin,enabled?GPIO_PIN_SET:GPIO_PIN_RESET);} /* 控制模块 RXEN：高电平开启接收射频通路。 */
static int check_status(void)
{
    sx126x_chip_status_t s;
    if(sx126x_get_status(0,&s)!=SX126X_STATUS_OK)return 0;
    return s.chip_mode>=SX126X_CHIP_MODE_STBY_RC&&s.chip_mode<=SX126X_CHIP_MODE_TX&&s.cmd_status!=SX126X_CMD_STATUS_CMD_TIMEOUT&&s.cmd_status!=SX126X_CMD_STATUS_CMD_PROCESS_ERROR&&s.cmd_status!=SX126X_CMD_STATUS_CMD_EXEC_FAILURE;
}
#define TRY(call) do{if((call)!=SX126X_STATUS_OK)goto fail;}while(0) /* 初始化命令失败立即跳转统一出口，关闭接收通路并返回错误。 */
int Radio_Init(void)
{
    const sx126x_pa_cfg_params_t pa={4,7,0,1}; /* SX1262 功放配置，实际发射功率由后面的发射参数设置。 */
    const sx126x_mod_params_lora_t mod={(sx126x_lora_sf_t)LORA_SF_VALUE,(sx126x_lora_bw_t)LORA_BW_VALUE,(sx126x_lora_cr_t)LORA_CR_VALUE,0}; /* 选择 SF7、125 kHz、4/5 编码率，并关闭低数据率优化。 */
    const sx126x_pkt_params_lora_t packet={8,SX126X_LORA_PKT_EXPLICIT,TELEMETRY_FRAME_SIZE,true,false}; /* 八符号前导码、显式包头、16 字节载荷、PHY CRC 开启、标准 IQ。 */
    const uint8_t sync[2]={(uint8_t)(LORA_SYNC_WORD>>8),(uint8_t)LORA_SYNC_WORD}; /* 同步字寄存器使用高字节在前，与应用数据帧的小端格式不同。 */
    uint8_t readback[2]={0};
    const uint16_t mask=SX126X_IRQ_TX_DONE|SX126X_IRQ_RX_DONE|SX126X_IRQ_TIMEOUT|SX126X_IRQ_CRC_ERROR|SX126X_IRQ_HEADER_ERROR; /* 监听发射完成、接收完成、超时、CRC 错误及包头错误。 */
    rx_enable(0);rx_active=0;irq_pending=0;last_poll=HAL_GetTick();
    TRY(sx126x_reset(0));TRY(sx126x_set_standby(0,SX126X_STANDBY_CFG_RC));if(!check_status())goto fail; /* 复位模块并进入 RC 待机，再确认芯片返回的状态有效。 */
    TRY(sx126x_set_reg_mode(0,SX126X_REG_MODE_LDO)); /* 使用 LDO 供电模式。 */
    TRY(sx126x_set_pkt_type(0,SX126X_PKT_TYPE_LORA));TRY(sx126x_cal(0,SX126X_CAL_ALL)); /* 切换到 LoRa 并执行芯片内部校准。 */
    if(LORA_FREQUENCY_HZ>900000000UL){TRY(sx126x_cal_img(0,0xE1,0xE9));} /* 按工作频段选择镜像校准参数；当前 915 MHz 采用此分支。 */
    else{TRY(sx126x_cal_img(0,0xD7,0xD8));}
    TRY(sx126x_set_rf_freq(0,LORA_FREQUENCY_HZ));TRY(sx126x_cfg_tx_clamp(0)); /* 设置载波频率并配置发射钳位保护。 */
    TRY(sx126x_set_ocp_value(0,0x38));TRY(sx126x_set_pa_cfg(0,&pa)); /* 配置过流保护及功放参数。 */
    TRY(sx126x_set_tx_params(0,LORA_POWER_DBM,SX126X_RAMP_200_US)); /* 设为 14 dBm 发射功率和 200 微秒功率爬升时间。 */
    TRY(sx126x_set_buffer_base_address(0,0,128));TRY(sx126x_set_lora_mod_params(0,&mod)); /* TX 缓冲区从 0 开始，RX 从 128 开始，然后设置调制参数。 */
    TRY(sx126x_set_lora_pkt_params(0,&packet));TRY(sx126x_write_register(0,SX126X_REG_LR_SYNCWORD,sync,2)); /* 写入包参数和同步字，接收端必须使用兼容配置。 */
    TRY(sx126x_read_register(0,SX126X_REG_LR_SYNCWORD,readback,2));
    if(readback[0]!=sync[0]||readback[1]!=sync[1])goto fail; /* Also detects disconnected/floating MISO. */ /* 回读同步字验证 SPI 通信，可发现 MISO 断线或悬空。 */
    TRY(sx126x_set_dio2_as_rf_sw_ctrl(0,true));TRY(sx126x_set_rx_tx_fallback_mode(0,SX126X_FALLBACK_STDBY_RC)); /* 由 DIO2 驱动 TXEN，收发完成后自动回 RC 待机。 */
    TRY(sx126x_set_dio_irq_params(0,mask,mask,0,0));TRY(sx126x_cfg_rx_boosted(0,true)); /* 将所需 IRQ 映射到 DIO1，并开启接收增益增强。 */
    TRY(sx126x_clear_device_errors(0));TRY(sx126x_clear_irq_status(0,SX126X_IRQ_ALL)); /* 清除旧错误及旧中断标志，避免初始化后误判事件。 */
    if(!check_status())goto fail;
    return 1;
fail:rx_enable(0);return 0;
}
int Radio_Standby(void)
{
    int ok;
    rx_enable(0);
    ok=(sx126x_set_standby(0,SX126X_STANDBY_CFG_RC)==SX126X_STATUS_OK);
    if(rx_active){
        rx_active=0;
        if(ok&&sx126x_handle_rx_done(0)!=SX126X_STATUS_OK)ok=0; /* 退出定时 RX 时清理内部 RTC 和超时事件，避免影响下一次收发。 */
    }
    return ok;
}
int Radio_Send(const uint8_t frame[TELEMETRY_FRAME_SIZE])
{
    if(!frame||!Radio_Standby())return 0; /* 发射前先退出接收，确保半双工射频状态正确。 */
    irq_pending=0;
    if(sx126x_clear_irq_status(0,SX126X_IRQ_ALL)!=SX126X_STATUS_OK||sx126x_write_buffer(0,0,frame,TELEMETRY_FRAME_SIZE)!=SX126X_STATUS_OK)return 0; /* 清除旧 IRQ，并把完整 16 字节帧写入 TX 缓冲区。 */
    return sx126x_set_tx(0,ACK_TX_TIMEOUT_MS)==SX126X_STATUS_OK; /* 启动有超时保护的发射；函数成功不等于接收端已经收到。 */
}
int Radio_Receive(uint32_t timeout_ms)
{
    if(timeout_ms==0U||!Radio_Standby())return 0; /* 接收窗口必须非零，且先确保模块回到待机。 */
    irq_pending=0;
    if(sx126x_clear_irq_status(0,SX126X_IRQ_ALL)!=SX126X_STATUS_OK)return 0;
    rx_enable(1);rx_active=1; /* 打开接收射频通路并标记定时接收已启动。 */
    if(sx126x_set_rx(0,timeout_ms)!=SX126X_STATUS_OK){rx_enable(0);return 0;}
    return 1;
}
void Radio_NotifyIrq(void){irq_pending=1;} /* 供 EXTI 回调调用，仅置位通知，不在中断内读写 SPI。 */
RadioEvent Radio_Poll(uint8_t frame[TELEMETRY_FRAME_SIZE],uint8_t *size)
{
    sx126x_irq_mask_t irq=0;sx126x_rx_buffer_status_t buffer;uint32_t now=HAL_GetTick();
    *size=0;
    if(!irq_pending&&(uint32_t)(now-last_poll)<5U)return RADIO_NONE; /* 有中断立即处理，否则每五毫秒轮询一次，防止漏掉通知。 */
    irq_pending=0;last_poll=now;
    if(sx126x_get_and_clear_irq_status(0,&irq)!=SX126X_STATUS_OK){rx_enable(0);return RADIO_FAULT;} /* 一次取得并清除 IRQ，失败时关闭接收通路并报告硬件故障。 */
    if((irq&SX126X_IRQ_RX_DONE)||(rx_active&&(irq&(SX126X_IRQ_CRC_ERROR|SX126X_IRQ_HEADER_ERROR|SX126X_IRQ_TIMEOUT)))){
        rx_enable(0);rx_active=0;
        /* Semtech workaround: stop RX RTC and clear the timeout event, including
           RX_DONE|CRC_ERROR and timed-out reception before another TX/RX. */
        if(sx126x_handle_rx_done(0)!=SX126X_STATUS_OK)return RADIO_FAULT; /* 接收完成或异常退出后执行 Semtech 定时接收清理流程。 */
    }
    if(irq&(SX126X_IRQ_CRC_ERROR|SX126X_IRQ_HEADER_ERROR)){rx_enable(0);return RADIO_BAD_PACKET;} /* 先检查物理层错误，即使同时有 RX_DONE 也不能接受坏包。 */
    if(irq&SX126X_IRQ_RX_DONE){
        rx_enable(0);
        if(sx126x_get_rx_buffer_status(0,&buffer)!=SX126X_STATUS_OK)return RADIO_FAULT;
        if(buffer.pld_len_in_bytes!=TELEMETRY_FRAME_SIZE)return RADIO_BAD_PACKET; /* 接收长度必须恰为协议规定的 16 字节。 */
        if(sx126x_read_buffer(0,buffer.buffer_start_pointer,frame,buffer.pld_len_in_bytes)!=SX126X_STATUS_OK)return RADIO_FAULT; /* 按芯片返回的接收起始位置读取数据，而非假设固定地址。 */
        *size=buffer.pld_len_in_bytes;return RADIO_RX_DONE;
    }
    if(irq&SX126X_IRQ_TX_DONE)return RADIO_TX_DONE; /* 仅报告本地发射完成，上层还需继续等待 ACK。 */
    if(irq&SX126X_IRQ_TIMEOUT){rx_enable(0);return RADIO_TIMEOUT;}
    return RADIO_NONE;
}

