#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int BaseType_t;
typedef struct { unsigned Instance; } UART_HandleTypeDef;
#define USART3 3U
#define pdFALSE 0
#define portYIELD_FROM_ISR(wake) ((void)(wake))
static uint8_t esp_rx[1024], collected[4096];
static uint16_t esp_pos;
static volatile uint16_t esp_rx_bytes;
static volatile uint8_t esp_rx_error;
static void *gw_esp_stream;
static size_t used, calls;
static unsigned short_write;
static size_t xStreamBufferSendFromISR(void *stream, const void *p, size_t n, BaseType_t *wake)
{
    (void)stream;
    (void)wake;
    /* FreeRTOS实机断言要求写入长度大于0，原回绕分支会在这里失败。 */
    assert(n > 0 && used + n <= sizeof collected);
    memcpy(collected + used, p, n);
    used += n;
    calls++;
    return short_write ? n - 1 : n;
}
/* 构建脚本从真实gw_bsp.c提取该回调，避免测试另一份复制实现。 */
#include "esp_dma_callback.inc"
int main(void)
{
    UART_HandleTypeDef uart = {USART3}, other = {2};
    size_t i, saved;
    for (i = 0; i < sizeof esp_rx; ++i)
        esp_rx[i] = (uint8_t)(i % 251);
    HAL_UARTEx_RxEventCallback(&uart, 512);
    HAL_UARTEx_RxEventCallback(&uart, 1024);
    HAL_UARTEx_RxEventCallback(&uart, 70);
    assert(used == 1094 && calls == 3 && esp_pos == 70 && !esp_rx_error);
    for (i = 0; i < used; ++i)
        assert(collected[i] == esp_rx[i % sizeof esp_rx]);
    HAL_UARTEx_RxEventCallback(&uart, 0);
    HAL_UARTEx_RxEventCallback(&uart, 512);
    assert(used == 2560 && esp_rx_bytes == 2560 && !esp_rx_error);
    saved = calls;
    HAL_UARTEx_RxEventCallback(&uart, 512);
    HAL_UARTEx_RxEventCallback(&uart, 1025);
    HAL_UARTEx_RxEventCallback(&other, 600);
    assert(calls == saved);
    short_write = 1;
    HAL_UARTEx_RxEventCallback(&uart, 600);
    assert(esp_rx_error);
    puts("Real ESP DMA callback wraparound and short-write tests passed");
    return 0;
}
