#include "gw_bsp.h"
#include "gateway.h"
#include "spi.h"
#include "usart.h"
#include "task.h"
#include <string.h>
static osMutexId_t radio_mutex, flash_mutex, esp_mutex, rs_mutex;
static osSemaphoreId_t radio_done, esp_done, rs_done;
static volatile uint8_t radio_error, esp_error, esp_rx_error, rs_error;
static uint8_t esp_rx[1024], mb_byte;
static uint16_t esp_pos;
static volatile uint16_t esp_last_uart_error, esp_rx_bytes;
static uint32_t flash_yield_tick;
void Bsp_Init(void)
{
    const osMutexAttr_t attr = {"bus", osMutexPrioInherit, 0, 0};
    radio_mutex = osMutexNew(&attr);
    /* 每类总线独立加锁，避免Flash等待期间阻塞另一路SPI上的LoRa。 */
    flash_mutex = osMutexNew(&attr);
    esp_mutex = osMutexNew(&attr);
    rs_mutex = osMutexNew(&attr);
    radio_done = osSemaphoreNew(1, 0, 0);
    esp_done = osSemaphoreNew(1, 0, 0);
    rs_done = osSemaphoreNew(1, 0, 0);
    configASSERT(radio_mutex && flash_mutex && esp_mutex && rs_mutex && radio_done && esp_done &&
                 rs_done);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
uint32_t Bsp_Cycles(void)
{
    return DWT->CYCCNT;
}
/* A bounded state machine yields while BUSY is high and blocks on DMA completion. */
int Bsp_LoraTransfer(const uint8_t *tx, uint8_t *rx, uint16_t n)
{
    typedef enum
    {
        BUS_WAIT_BUSY,
        BUS_START,
        BUS_WAIT_DMA,
        BUS_FINISH,
        BUS_ERROR
    } BusState;
    BusState state = BUS_WAIT_BUSY;
    uint32_t start = HAL_GetTick();
    uint8_t error;
    int ok = 0;
    if (!n || n > 260 || osMutexAcquire(radio_mutex, 50) != osOK)
        return 0;
    (void)osSemaphoreAcquire(radio_done, 0);
    /* 清除旧完成信号，防止误认为本次DMA已经完成。 */
    taskENTER_CRITICAL();
    radio_error = 0;
    taskEXIT_CRITICAL();
    for (;;)
    {
        switch (state)
        {
        case BUS_WAIT_BUSY:
            /* BUSY期间让出CPU，100ms仍未释放则退出到错误状态。 */
            if (HAL_GPIO_ReadPin(LORA_BUSY_GPIO_Port, LORA_BUSY_Pin) == GPIO_PIN_RESET)
                state = BUS_START;
            else if (HAL_GetTick() - start >= 100)
                state = BUS_ERROR;
            else
                osDelay(1);
            break;
        case BUS_START:
            HAL_GPIO_WritePin(LORA_NSS_GPIO_Port, LORA_NSS_Pin, GPIO_PIN_RESET);
            state = HAL_SPI_TransmitReceive_DMA(&hspi3, (uint8_t *)tx, rx, n) == HAL_OK
                        ? BUS_WAIT_DMA
                        : BUS_ERROR;
            break;
        case BUS_WAIT_DMA:
            if (osSemaphoreAcquire(radio_done, 50) != osOK)
            {
                state = BUS_ERROR;
                break;
            }
            taskENTER_CRITICAL();
            error = radio_error;
            taskEXIT_CRITICAL();
            state = error ? BUS_ERROR : BUS_FINISH;
            break;
        case BUS_FINISH:
            ok = 1;
            goto done;
        case BUS_ERROR:
            (void)HAL_SPI_Abort(&hspi3);
            /* 先停止DMA再返回，确保DMA不再访问调用者的栈缓冲区。 */
            goto done;
        default:
            goto done;
        }
    }
done:
    HAL_GPIO_WritePin(LORA_NSS_GPIO_Port, LORA_NSS_Pin, GPIO_PIN_SET);
    osMutexRelease(radio_mutex);
    return ok;
}
int Bsp_EspTx(const uint8_t *p, uint16_t n)
{
    int ok = 0;
    uint8_t error;
    if (osMutexAcquire(esp_mutex, 100) != osOK)
        return 0;
    (void)osSemaphoreAcquire(esp_done, 0);
    taskENTER_CRITICAL();
    esp_error = 0;
    taskEXIT_CRITICAL();
    if (HAL_UART_Transmit_DMA(&huart3, (uint8_t *)p, n) == HAL_OK &&
        osSemaphoreAcquire(esp_done, 250) == osOK)
    {
        taskENTER_CRITICAL();
        error = esp_error;
        taskEXIT_CRITICAL();
        ok = !error;
    }
    if (!ok)
        (void)HAL_UART_AbortTransmit(&huart3);
    /* 发送结束或同步中止后才能释放锁和调用者缓冲区。 */
    osMutexRelease(esp_mutex);
    return ok;
}
int Bsp_EspRxStart(void)
{
    int ok;
    HAL_UART_AbortReceive(&huart3);
    taskENTER_CRITICAL();
    esp_pos = 0;
    esp_error = 0;
    esp_rx_error = 0;
    taskEXIT_CRITICAL();
    ok = HAL_UARTEx_ReceiveToIdle_DMA(&huart3, esp_rx, sizeof esp_rx) == HAL_OK;
    return ok;
}
int Bsp_EspHealthy(void)
{
    uint8_t error;
    taskENTER_CRITICAL();
    error = esp_rx_error;
    taskEXIT_CRITICAL();
    /* 此标志由ISR写入，任务读取放在临界区；TX重试不能清掉RX错误。 */
    return !error;
}
void Bsp_EspDiagnostics(uint16_t *error, uint16_t *bytes)
{
    /* ISR写入的诊断量在任务中用临界区读取，避免读取到不一致的快照。 */
    taskENTER_CRITICAL();
    *error = (uint16_t)(esp_last_uart_error | (esp_rx_error ? 0x8000U : 0U));
    *bytes = esp_rx_bytes;
    taskEXIT_CRITICAL();
}
int Bsp_ModbusTx(const uint8_t *p, uint16_t n)
{
    int ok = 0;
    uint8_t error;
    if (osMutexAcquire(rs_mutex, 50) != osOK)
        return 0;
    (void)osSemaphoreAcquire(rs_done, 0);
    taskENTER_CRITICAL();
    rs_error = 0;
    taskEXIT_CRITICAL();
    HAL_GPIO_WritePin(RS485_DE_GPIO_Port, RS485_DE_Pin, GPIO_PIN_SET);
    if (HAL_UART_Transmit_IT(&huart2, (uint8_t *)p, n) == HAL_OK &&
        osSemaphoreAcquire(rs_done, 100) == osOK)
    {
        taskENTER_CRITICAL();
        error = rs_error;
        taskEXIT_CRITICAL();
        ok = !error;
    }
    if (!ok)
        HAL_UART_AbortTransmit(&huart2);
    HAL_GPIO_WritePin(RS485_DE_GPIO_Port, RS485_DE_Pin, GPIO_PIN_RESET);
    /* UART完成回调在最后停止位发完后到达，再切回接收，避免截断CRC。 */
    osMutexRelease(rs_mutex);
    return ok;
}
void Bsp_ModbusRxStart(void)
{
    (void)HAL_UART_Receive_IT(&huart2, &mb_byte, 1);
}
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h)
{
    if (h->Instance == SPI3)
        (void)osSemaphoreRelease(radio_done);
}
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h)
{
    if (h->Instance == SPI3)
    {
        radio_error = 1;
        (void)osSemaphoreRelease(radio_done);
    }
}
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h)
{
    if (h->Instance == USART3)
        (void)osSemaphoreRelease(esp_done);
    else if (h->Instance == USART2)
        (void)osSemaphoreRelease(rs_done);
}
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *h, uint16_t size)
{
    BaseType_t wake = pdFALSE;
    size_t accepted = 0, want = 0;
    if (h->Instance != USART3 || size > sizeof esp_rx || size == esp_pos)
        return;
    /* 半满、全满及IDLE事件共用游标，只搬运新增部分并处理DMA回绕。 */
    if (size > esp_pos)
    {
        want = size - esp_pos;
        accepted = xStreamBufferSendFromISR(gw_esp_stream, esp_rx + esp_pos, want, &wake);
    }
    else
    {
        want = sizeof esp_rx - esp_pos;
        /* 上次全满回调的游标可能等于1024，此时尾段为0。
         * FreeRTOS禁止0字节写入；空尾段、空头段都必须跳过。 */
        if (want)
            accepted = xStreamBufferSendFromISR(gw_esp_stream, esp_rx + esp_pos, want, &wake);
        want += size;
        if (size)
            accepted += xStreamBufferSendFromISR(gw_esp_stream, esp_rx, size, &wake);
    }
    esp_pos = size;
    esp_rx_bytes = (uint16_t)(esp_rx_bytes + want);
    if (accepted != want)
        esp_rx_error = 1;
    /* ISR只复制数据并唤醒任务，AT/MQTT解析放在任务上下文。 */
    portYIELD_FROM_ISR(wake);
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
    if (h->Instance == USART2)
    {
        BaseType_t wake = pdFALSE;
        ModbusByte b;
        b.byte = mb_byte;
        b.cycles = Bsp_Cycles();
        /* 保存字节到达时间，任务即使晚处理也能判断Modbus帧间隔。 */
        (void)xQueueSendFromISR(gw_modbus_bytes, &b, &wake);
        (void)HAL_UART_Receive_IT(&huart2, &mb_byte, 1);
        portYIELD_FROM_ISR(wake);
    }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
    if (h->Instance == USART3)
    {
        esp_last_uart_error = (uint16_t)(h->ErrorCode & 0x7fffU);
        esp_error = 1;
        esp_rx_error = 1;
        (void)osSemaphoreRelease(esp_done);
    }
    else if (h->Instance == USART2)
    {
        rs_error = 1;
        (void)osSemaphoreRelease(rs_done);
    }
}
/* Flash commands serialize both SPI transactions and the NOR busy interval. */
static int flash_cmd(const uint8_t *cmd, uint16_t n, const uint8_t *tx, uint8_t *rx, uint16_t size)
{
    int ok;
    HAL_GPIO_WritePin(FLASH_CS_GPIO_Port, FLASH_CS_Pin, GPIO_PIN_RESET);
    ok = HAL_SPI_Transmit(&hspi2, (uint8_t *)cmd, n, 10) == HAL_OK;
    if (ok && size)
    {
        if (tx)
            ok = HAL_SPI_Transmit(&hspi2, (uint8_t *)tx, size, 20) == HAL_OK;
        else
            ok = HAL_SPI_Receive(&hspi2, rx, size, 20) == HAL_OK;
    }
    HAL_GPIO_WritePin(FLASH_CS_GPIO_Port, FLASH_CS_Pin, GPIO_PIN_SET);
    return ok;
}
static int flash_wait(uint32_t timeout)
{
    /* NOR内部编程/擦除等待使用状态机和osDelay，不能靠WIP忙循环占满CPU。 */
    typedef enum
    {
        FLASH_STATUS,
        FLASH_WAIT,
        FLASH_READY,
        FLASH_ERROR
    } FlashState;
    FlashState state = FLASH_STATUS;
    uint32_t start = HAL_GetTick();
    uint8_t cmd = 5, status;
    for (;;)
    {
        switch (state)
        {
        case FLASH_STATUS:
            if (!flash_cmd(&cmd, 1, 0, &status, 1))
                state = FLASH_ERROR;
            else
                state = (status & 1) ? FLASH_WAIT : FLASH_READY;
            break;
        case FLASH_WAIT:
            if (HAL_GetTick() - start >= timeout)
                state = FLASH_ERROR;
            else
            {
                osDelay(1);
                state = FLASH_STATUS;
            }
            break;
        case FLASH_READY:
            return 1;
        case FLASH_ERROR:
            return 0;
        default:
            return 0;
        }
    }
}
static int flash_read(void *ctx, uint32_t a, uint8_t *p, size_t n)
{
    uint8_t cmd[4] = {3, 0, 0, 0};
    int ok, yield = 0;
    (void)ctx;
    if (a + n > 0x1000000UL || n > 4096 || osMutexAcquire(flash_mutex, 1000) != osOK)
        return 0;
    cmd[1] = (uint8_t)(a >> 16);
    cmd[2] = (uint8_t)(a >> 8);
    cmd[3] = (uint8_t)a;
    ok = flash_wait(1000) && flash_cmd(cmd, 4, 0, p, (uint16_t)n);
    /* Boot/recovery can scan megabytes. Time-slicing helps equal priorities,
     * but the lower-priority LCD needs an actual blocked interval as well. */
    if (HAL_GetTick() - flash_yield_tick >= 2)
    {
        flash_yield_tick = HAL_GetTick();
        yield = 1;
    }
    osMutexRelease(flash_mutex);
    if (yield)
        osDelay(1);
    /* 主动让出发生在解锁后，使低优先级LCD也能在长扫描期间运行。 */
    return ok;
}
static int flash_modify(uint32_t a, const uint8_t *p, size_t n, int erase)
{
    uint8_t cmd[4], we = 6, status, rs = 5;
    int ok;
    if (a >= 0x1000000UL || (!erase && (!n || n > 256 || a / 256 != (a + n - 1) / 256)) ||
        (erase && a % 4096) || osMutexAcquire(flash_mutex, 1500) != osOK)
        return 0;
    cmd[0] = erase ? 0x20 : 2;
    cmd[1] = (uint8_t)(a >> 16);
    cmd[2] = (uint8_t)(a >> 8);
    cmd[3] = (uint8_t)a;
    ok = flash_wait(1000) && flash_cmd(&we, 1, 0, 0, 0) && flash_cmd(&rs, 1, 0, &status, 1) &&
         (status & 2) && flash_cmd(cmd, 4, p, 0, (uint16_t)n) && flash_wait(erase ? 1000 : 20);
    /* 锁覆盖WREN、WEL确认、命令和WIP等待，其他任务不能插入Flash命令。 */
    osMutexRelease(flash_mutex);
    return ok;
}
static int flash_program(void *ctx, uint32_t a, const uint8_t *p, size_t n)
{
    (void)ctx;
    return flash_modify(a, p, n, 0);
}
static int flash_erase(void *ctx, uint32_t a)
{
    (void)ctx;
    return flash_modify(a, 0, 0, 1);
}
int Bsp_FlashProbe(void)
{
    uint8_t cmd = 0x9f, id[3];
    int ok;
    if (osMutexAcquire(flash_mutex, 100) != osOK)
        return 0;
    ok = flash_wait(1000) && flash_cmd(&cmd, 1, 0, id, 3) && id[0] != 0 && id[0] != 255 &&
         id[2] == 0x18;
    osMutexRelease(flash_mutex);
    return ok;
}
FlashIo Bsp_FlashIo(void)
{
    FlashIo io = {0, flash_read, flash_program, flash_erase};
    return io;
}
