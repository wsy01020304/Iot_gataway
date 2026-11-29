#include "gateway.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
GwStatus gw_status;
osMessageQueueId_t gw_cloud_queue, gw_ack_queue, gw_baseline_queue;
StreamBufferHandle_t gw_esp_stream;
static jmp_buf finished;
static uint32_t tick;
static unsigned rx_starts, at_sent, released, fault_injected, inject_fault, fail_restart;
static int rx_healthy;
static unsigned probe_enabled, probe_bytes;
static unsigned late_ready, ready_delivered, ok_delivered, ate_sent;
static unsigned late_boot, first_at_tick;
static unsigned cloud_flow, mismatch_echo, record_given, records_acked, baselines_sent, echo_acks;
static uint8_t pending[1024];
static size_t pending_used;
static unsigned idle_test, ping_count, sub_count;
static void append_rx(const void *p, size_t n)
{
    assert(pending_used + n <= sizeof pending);
    memcpy(pending + pending_used, p, n);
    pending_used += n;
}
static void append_ipd(const uint8_t *p, size_t n)
{
    char header[32];
    int len = snprintf(header, sizeof header, "+IPD,%u:", (unsigned)n);
    append_rx(header, (size_t)len);
    append_rx(p, n);
}
void Gw_StatusLock(void)
{
}
void Gw_StatusUnlock(void)
{
}
uint32_t HAL_GetTick(void)
{
    return tick;
}
void HAL_GPIO_WritePin(unsigned port, unsigned pin, unsigned value)
{
    (void)port;
    (void)pin;
    released = value;
}
void osDelay(uint32_t ticks)
{
    tick += ticks;
    /* 模拟ESP启动输出导致HAL中止RX DMA；错误标志只能由重新启动接收清除。 */
    if (inject_fault && released && !fault_injected)
    {
        fault_injected = 1;
        rx_healthy = 0;
    }
    if (tick > (idle_test ? 70000U : (late_ready ? 6000U : (late_boot ? 2500U : 1900U))))
        longjmp(finished, 1);
}
size_t xStreamBufferReceive(StreamBufferHandle_t s, void *p, size_t n, uint32_t timeout)
{
    (void)s;
    (void)timeout;
    if (cloud_flow && pending_used)
    {
        size_t count = pending_used < n ? pending_used : n;
        memcpy(p, pending, count);
        pending_used -= count;
        memmove(pending, pending + count, pending_used);
        return count;
    }
    if (!late_ready && tick >= (late_boot ? 2000U : 1600U) && !ready_delivered)
    {
        memcpy(p, "ready\r\n", 7);
        ready_delivered = 1;
        return 7;
    }
    if (late_ready && at_sent && (!ready_delivered || late_ready == 2))
    {
        const char ready[] = "\r\nready\r\n";
        assert(n >= sizeof ready - 1);
        memcpy(p, ready, sizeof ready - 1);
        ready_delivered = 1;
        return sizeof ready - 1;
    }
    if (late_ready && at_sent >= 2 && !ok_delivered)
    {
        memcpy(p, "OK\r\n", 4);
        ok_delivered = 1;
        return 4;
    }
    if (probe_enabled && at_sent && probe_bytes < 640)
    {
        size_t i, count = 640 - probe_bytes;
        if (count > n)
            count = n;
        for (i = 0; i < count; ++i)
            ((uint8_t *)p)[i] = ((probe_bytes + i) % 16 == 15) ? '\n' : 'A';
        probe_bytes += (unsigned)count;
        return count;
    }
    return 0;
}
int xStreamBufferReset(StreamBufferHandle_t s)
{
    (void)s;
    return 0;
}
int osMessageQueueGet(osMessageQueueId_t q, void *m, void *p, uint32_t timeout)
{
    (void)p;
    (void)timeout;
    if (cloud_flow && q == gw_cloud_queue && !record_given)
    {
        CloudRecord *record = m;
        memset(record, 0, sizeof *record);
        record->sample.node = 1;
        record->sample.sequence = 7;
        record->sample.temperature = 25;
        record->sample.humidity = 60;
        record->block = 2;
        record->index = 3;
        record_given = 1;
        return osOK;
    }
    return -1;
}
int osMessageQueuePut(osMessageQueueId_t q, const void *m, unsigned p, uint32_t timeout)
{
    (void)p;
    (void)timeout;
    if (cloud_flow && q == gw_ack_queue)
    {
        const CloudRecord *record = m;
        assert(record->block == 2 && record->index == 3);
        records_acked++;
    }
    if (cloud_flow && q == gw_baseline_queue)
        baselines_sent++;
    return osOK;
}
int Bsp_EspHealthy(void)
{
    return rx_healthy;
}
void Bsp_EspDiagnostics(uint16_t *error, uint16_t *bytes)
{
    *error = rx_healthy ? 0 : 0x8000;
    *bytes = 0;
}
int Bsp_EspRxStart(void)
{
    ++rx_starts;
    if (fail_restart && rx_starts == 2)
        return 0;
    rx_healthy = 1;
    return 1;
}
int Bsp_EspTx(const uint8_t *p, uint16_t n)
{
    if (cloud_flow)
    {
        if (p[0] == 0x10)
        {
            const uint8_t connack[] = {0x20, 2, 1, 0};
            append_rx("SEND OK\r\n", 9);
            append_ipd(connack, sizeof connack);
        }
        else if (p[0] == 0x82)
        {
            sub_count++;
            uint8_t suback[] = {0x90, 3, p[2], p[3], 0};
            append_rx("SEND OK\r\n", 9);
            append_ipd(suback, sizeof suback);
        }
        else if (p[0] == 0x32)
        {
            uint8_t echo[512];
            assert(n <= sizeof echo);
            memcpy(echo, p, n);
            if (mismatch_echo)
                echo[n - 1] ^= 1;
            append_rx("SEND OK\r\n", 9);
            append_ipd(echo, n);
        }
        else if (p[0] == 0xc0 && n == 2)
        {
            const uint8_t pong[] = {0xd0, 0};
            assert(p[1] == 0);
            ping_count++;
            append_rx("SEND OK\r\n", 9);
            append_ipd(pong, sizeof pong);
        }
        else if (p[0] == 0x40 && n == 4)
        {
            echo_acks++;
            append_rx("SEND OK\r\n", 9);
        }
        else if (n >= 11 && memcmp(p, "AT+CIPSEND=", 11) == 0)
            append_rx("\r\nOK\r\n>", 7);
        else
            append_rx("\r\nOK\r\n", 6);
    }
    if (n == 4 && memcmp(p, "AT\r\n", 4) == 0)
    {
        if (!at_sent)
            first_at_tick = tick;
        ++at_sent;
    }
    if (n == 6 && memcmp(p, "ATE0\r\n", 6) == 0)
        ++ate_sent;
    return 1;
}
static void run(unsigned fault, unsigned restart_failure)
{
    tick = rx_starts = at_sent = released = fault_injected = 0;
    probe_bytes = 0;
    ready_delivered = ok_delivered = ate_sent = 0;
    first_at_tick = 0;
    pending_used = record_given = records_acked = baselines_sent = echo_acks = 0;
    ping_count = sub_count = 0;
    memset(&gw_status, 0, sizeof gw_status);
    rx_healthy = 1;
    inject_fault = fault;
    fail_restart = restart_failure;
    if (!setjmp(finished))
        Esp_Task(0);
}
int main(void)
{
    run(1, 0);
    assert(fault_injected && rx_starts >= 2 && at_sent == 1);
    run(0, 0);
    assert(at_sent == 1);
    run(1, 1);
    assert(at_sent == 0);
    probe_enabled = 1;
    run(0, 0);
    assert(probe_bytes == 640 && gw_status.esp_probe_used == 512);
    assert(gw_status.esp_probe[0] == 'A' && gw_status.esp_probe[511] == '\n');
    probe_enabled = 0;
    late_ready = 1;
    run(0, 0);
    assert(ready_delivered && at_sent == 2 && ate_sent == 1);
    late_ready = 2;
    run(0, 0);
    assert(at_sent == 2 && ate_sent == 0); /* 连续ready不能导致无限重发。 */
    late_ready = 0;
    late_boot = 1;
    run(0, 0);
    assert(at_sent == 1 && first_at_tick >= 2000);
    late_boot = 0;
    cloud_flow = 1;
    gw_cloud_queue = (void *)1;
    gw_ack_queue = (void *)2;
    gw_baseline_queue = (void *)3;
    run(0, 0);
    assert(record_given && records_acked == 1 && baselines_sent == 1 && echo_acks == 1);
    assert(gw_status.cloud_count == 1 && gw_status.mqtt_connected);
    mismatch_echo = 1;
    run(0, 0);
    assert(record_given && records_acked == 0 && baselines_sent == 0 && echo_acks == 0);
    assert(gw_status.cloud_count == 0);
    mismatch_echo = 0;
    idle_test = 1;
    run(0, 0);
    assert(sub_count >= 3 && ping_count == 0 && at_sent == 1 && gw_status.mqtt_connected);
    puts("ESP task boot, cloud echo, mismatch rejection and 70-second idle tests passed");
    return 0;
}
