#include "gateway.h"
#include "gateway_config.h"
#include "gw_bsp.h"
#include "flash_ring.h"
#include "task.h"
#include <string.h>
osMessageQueueId_t gw_raw_queue, gw_store_queue, gw_cloud_queue, gw_ack_queue, gw_baseline_queue;
QueueHandle_t gw_modbus_bytes;
StreamBufferHandle_t gw_esp_stream;
GwStatus gw_status;
static osMutexId_t status_mutex;
static FlashRing ring;
static GwRoute route;
static osThreadId_t task_handles[GW_TASK_COUNT];
static void backup_access(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_PWREN | RCC_APB1ENR_BKPEN;
    (void)RCC->APB1ENR;
    PWR->CR |= PWR_CR_DBP;
}
void Gw_Reset(uint16_t reason)
{
    uint32_t sp = __get_PSP(), pc = 0, fault = SCB->CFSR;
    __disable_irq();
    backup_access();
    /* 仅在线程异常帧确实位于PSP时读取PC；嵌套ISR故障置0，避免误报任务PC。 */
    if (__get_IPSR() >= 3 && __get_IPSR() <= 6 && (SCB->ICSR & SCB_ICSR_RETTOBASE_Msk) &&
        sp >= 0x20000000UL &&
        sp <= 0x2000ffe0UL && (sp & 3U) == 0)
        pc = ((const uint32_t *)sp)[6];
    /* 备份域跨软件复位保存原因，不写外部Flash，不增加缓存扇区磨损。 */
    BKP->DR1 = 0x4757;
    BKP->DR2 = reason;
    BKP->DR3 = (uint16_t)__get_IPSR();
    BKP->DR4 = (uint16_t)fault;
    BKP->DR5 = (uint16_t)(fault >> 16);
    BKP->DR6 = (uint16_t)pc;
    BKP->DR7 = (uint16_t)(pc >> 16);
    __DSB();
    NVIC_SystemReset();
}
void Gw_AssertAt(const char *file, unsigned line)
{
    const char *base = file;
    unsigned i;
    uint16_t tag = 0;
    for (i = 0; file[i] && i < 240; ++i)
        if (file[i] == '/' || file[i] == '\\')
            base = file + i + 1;
    for (i = 0; base[i] && i < 120; ++i)
        tag = (uint16_t)((tag * 33U) ^ (uint8_t)base[i]);
    backup_access();
    BKP->DR9 = tag;
    BKP->DR10 = (uint16_t)line;
    Gw_Reset(1);
}
void Gw_AssertFailed(void)
{
    Gw_Reset(1);
}
void Gw_StatusLock(void)
{
    configASSERT(osMutexAcquire(status_mutex, 100) == osOK);
}
void Gw_StatusUnlock(void)
{
    osMutexRelease(status_mutex);
}
void Gw_StatusRead(GwStatus *s)
{
    Gw_StatusLock();
    *s = gw_status;
    Gw_StatusUnlock();
}
static void create_task(unsigned index, osThreadFunc_t fn, const char *name, uint32_t bytes,
                        osPriority_t prio)
{
    osThreadAttr_t attr;
    memset(&attr, 0, sizeof attr);
    attr.name = name;
    attr.stack_size = bytes;
    attr.priority = prio;
    task_handles[index] = osThreadNew(fn, 0, &attr);
    configASSERT(task_handles[index]);
}
void Gw_HealthRead(GwHealth *health)
{
    unsigned i;
    health->heap_free = (uint32_t)xPortGetFreeHeapSize();
    health->heap_min = (uint32_t)xPortGetMinimumEverFreeHeapSize();
    for (i = 0; i < GW_TASK_COUNT; ++i)
    {
        health->stack_free[i] = (uint16_t)osThreadGetStackSpace(task_handles[i]);
        health->priority[i] = (uint16_t)osThreadGetPriority(task_handles[i]);
    }
}
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    backup_access();
    BKP->DR9 = name ? (uint16_t)(uint8_t)name[0] : 0;
    Gw_Reset(2);
}
void vApplicationMallocFailedHook(void)
{
    Gw_Reset(3);
}
void Gateway_Init(void)
{
    const osMutexAttr_t attr = {"status", osMutexPrioInherit, 0, 0};
    backup_access();
    if (BKP->DR1 != 0x4757)
    {
        BKP->DR1 = 0x4757;
        BKP->DR2 = BKP->DR3 = BKP->DR4 = BKP->DR5 = BKP->DR6 = BKP->DR7 = 0;
        BKP->DR8 = BKP->DR9 = BKP->DR10 = 0;
    }
    gw_status.reset_reason = (uint16_t)BKP->DR2;
    gw_status.reset_irq = (uint16_t)BKP->DR3;
    gw_status.reset_cfsr = BKP->DR4 | (BKP->DR5 << 16);
    gw_status.reset_pc = BKP->DR6 | (BKP->DR7 << 16);
    gw_status.reset_count = (uint16_t)(BKP->DR8 + 1U);
    gw_status.reset_tag = (uint16_t)BKP->DR9;
    gw_status.reset_line = (uint16_t)BKP->DR10;
    gw_status.reset_flags = (uint16_t)(RCC->CSR >> 24);
    BKP->DR8 = gw_status.reset_count;
    BKP->DR2 = BKP->DR3 = BKP->DR4 = BKP->DR5 = BKP->DR6 = BKP->DR7 = 0;
    BKP->DR9 = BKP->DR10 = 0;
    __HAL_RCC_CLEAR_RESET_FLAGS();
    /* 优先级继承避免低优先级任务持锁时，阻挡等待该锁的高优先级任务。 */
    status_mutex = osMutexNew(&attr);
    configASSERT(status_mutex);
    gw_raw_queue = osMessageQueueNew(32, sizeof(GwSample), 0);
    gw_store_queue = osMessageQueueNew(64, sizeof(GwSample), 0);
    /* 入库队列吸收Flash恢复扫描期间的短时积压；队列满仍须计数，不能无限扩容。 */
    gw_cloud_queue = osMessageQueueNew(1, sizeof(CloudRecord), 0);
    gw_ack_queue = osMessageQueueNew(1, sizeof(CloudRecord), 0);
    gw_baseline_queue = osMessageQueueNew(8, sizeof(GwSample), 0);
    gw_modbus_bytes = xQueueCreate(256, sizeof(ModbusByte));
    gw_esp_stream = xStreamBufferCreate(4096, 1);
    configASSERT(gw_raw_queue && gw_store_queue && gw_cloud_queue && gw_ack_queue &&
                 gw_baseline_queue && gw_modbus_bytes && gw_esp_stream);
    Bsp_Init();
    create_task(GW_TASK_LORA, LoRa_Task, "LoRa", 2048, osPriorityAboveNormal);
    create_task(GW_TASK_EDGE, Edge_Task, "Edge", 1536, osPriorityNormal);
    create_task(GW_TASK_FLASH, Storage_Task, "Flash", 2048, osPriorityNormal);
    create_task(GW_TASK_MQTT, Esp_Task, "MQTT", 4096, osPriorityNormal);
    create_task(GW_TASK_MODBUS, Modbus_Task, "Modbus", 2048, osPriorityAboveNormal);
    create_task(GW_TASK_LCD, Display_Task, "LCD", 2048, osPriorityBelowNormal);
    /* 接收任务优先级32，计算/存储/联网24，显示16；等待与主动让出保证其他任务运行。 */
}
void Edge_Task(void *arg)
{
    EdgeCore edge;
    GwSample s, reported;
    (void)arg;
    memset(&edge, 0, sizeof edge);
    for (;;)
    {
        unsigned i;
        for (i = 0; i < 8 && osMessageQueueGet(gw_baseline_queue, &reported, 0, 0) == osOK; i++)
            Edge_Reported(&edge, &reported);
        if (osMessageQueueGet(gw_raw_queue, &s, 0, 10) == osOK)
        {
            if (!Gw_Valid(&s))
            {
                edge.invalid++;
                osDelay(1);
                continue;
            }
            Gw_StatusLock();
            for (i = 0; i < GW_NODES; ++i)
                if (!gw_status.node_used[i] || gw_status.nodes[i].node == s.node)
                {
                    gw_status.nodes[i] = s;
                    gw_status.node_used[i] = 1;
                    break;
                }
            gw_status.latest = s;
            gw_status.have_sample = 1;
            gw_status.mirror = s; /* RS485镜像直接跟随合法样本，不等待死区判断或Flash。 */
            gw_status.have_mirror = 1;
            gw_status.mirror_block = 0;
            gw_status.mirror_index = 0;
            Gw_StatusUnlock();
            /* 本地显示先更新；处于死区内的数据不入库，但仍可看到最新温湿度。 */
            if (Edge_ShouldReport(&edge, &s) && osMessageQueuePut(gw_store_queue, &s, 0, 0) != osOK)
            {
                Gw_StatusLock();
                gw_status.queue_drops++;
                Gw_StatusUnlock();
            }
            Gw_StatusLock();
            gw_status.suppressed = edge.suppressed;
            Gw_StatusUnlock();
        }
        osDelay(1); /* Bounded ready time even with a permanently nonempty input queue. */
    }
}
void Storage_Task(void *arg)
{
    typedef enum { STORAGE_INIT, STORAGE_RUN, STORAGE_RECOVER, STORAGE_BACKOFF } StorageState;
    StorageState state = STORAGE_INIT;
    GwSample sample;
    CloudRecord current, ack;
    uint32_t retry = 0;
    uint8_t online, initialized = 0, result_pending = 0;
    int result;
    (void)arg;
    Route_Init(&route);
    for (;;)
    {
        Gw_StatusLock(); online = gw_status.mqtt_connected; Gw_StatusUnlock();
        /* 实时入口在Flash状态机之外，故障退避不阻塞数据转发。 */
        if (osMessageQueueGet(gw_store_queue, &sample, 0, 0) == osOK &&
            !Route_Offer(&route, &sample, online))
        {
            Gw_StatusLock(); gw_status.queue_drops++; Gw_StatusUnlock();
        }
        if (!result_pending && osMessageQueueGet(gw_ack_queue, &ack, 0, 0) == osOK)
            result_pending = 1;
        if (result_pending && !(ack.source == GW_SOURCE_FLASH && state != STORAGE_RUN))
        {
            result = Route_Complete(&route, &ring, &ack, ack.success); /* 按来源消费或保留，只有成功才推进消费进度。 */
            if (result >= 0) result_pending = 0;
            else { state = STORAGE_BACKOFF; retry = HAL_GetTick(); }
        }
        switch (state)
        {
        case STORAGE_INIT:
            if (Bsp_FlashProbe() && Fr_Init(&ring, Bsp_FlashIo(), GW_FLASH_BASE, GW_FLASH_SECTORS))
            { state = STORAGE_RUN; initialized = 1; }
            else { state = STORAGE_BACKOFF; retry = HAL_GetTick(); }
            break;
        case STORAGE_RUN:
            result = Route_Flush(&route, &ring); /* 仅完整127条写盘，未满RAM缓存仍可直接补发。 */
            if (result < 0) { state = STORAGE_BACKOFF; retry = HAL_GetTick(); }
            break;
        case STORAGE_RECOVER:
            /* 有Flash在途记录时保留块内读指针，待其确认后再扫描。 */
            if (route.active && route.current.source == GW_SOURCE_FLASH)
                state = STORAGE_RUN;
            else if (Bsp_FlashProbe() && Fr_Recover(&ring)) state = STORAGE_RUN;
            else { state = STORAGE_BACKOFF; retry = HAL_GetTick(); }
            break;
        case STORAGE_BACKOFF:
            if (HAL_GetTick() - retry >= 2000)
            {
                Gw_StatusLock(); gw_status.flash_errors++; Gw_StatusUnlock();
                state = initialized ? STORAGE_RECOVER : STORAGE_INIT;
            }
            break;
        default: state = STORAGE_INIT; break;
        }
        if (online && !route.active && !result_pending)
        {
            result = Route_Next(&route, &ring, state == STORAGE_RUN, &current); /* Flash不可用时仍允许选取实时/RAM数据。 */
            if (result == 1 && osMessageQueuePut(gw_cloud_queue, &current, 0, 0) != osOK)
                (void)Route_Complete(&route, &ring, &current, 0);
        }
        Gw_StatusLock();
        gw_status.flash_blocks = ring.unread_blocks;
        gw_status.flash_erases = ring.erase_commands;
        gw_status.flash_blank_skips = ring.blank_skips;
        gw_status.flash_write_failures = ring.write_failures;
        gw_status.flash_corrupt = ring.corrupt;
        gw_status.flash_write_inhibited = ring.write_inhibited;
        gw_status.flash_failure_streak = ring.consecutive_failures;
        Gw_StatusUnlock();
        osDelay(2); /* 主动让出CPU，避免存储任务持续占用同优先级任务的运行时间。 */
    }
}
