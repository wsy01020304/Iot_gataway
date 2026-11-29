#include "gateway.h"
#include "gateway_config.h"
#include "gw_bsp.h"
#include "esp_rx.h"
#include "task.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef enum
{
    ESP_RESET_LOW,
    ESP_RESET_HIGH,
    ESP_BOOT,
    ESP_AT,
    ESP_WAIT_AT,
    ESP_MQTT_CONNECT,
    ESP_SEND_PROMPT,
    ESP_SEND_BYTES,
    ESP_WAIT_SEND,
    ESP_WAIT_CONNACK,
    ESP_ONLINE,
    ESP_WAIT_PUBACK,
    ESP_WAIT_PING,
    ESP_DELIVER,
    ESP_ERROR,
    ESP_WAIT_READY,
    ESP_SUBSCRIBE,
    ESP_WAIT_SUBACK
} EspState;
static int send_text(const char *s)
{
    return Bsp_EspTx((const uint8_t *)s, (uint16_t)strlen(s));
}
static void mqtt_status(int connected)
{
    Gw_StatusLock();
    gw_status.mqtt_connected = (uint8_t)connected;
    Gw_StatusUnlock();
}
void Esp_Task(void *arg)
{
    EspState state = ESP_RESET_LOW, after_send = ESP_WAIT_CONNACK;
    EspState previous_state;
    EspRx rx;
    CloudRecord current;
    GwSample baseline;
    uint8_t bytes[128], packet[512];
    char command[256], payload[192];
    size_t packet_size = 0, n, i;
    uint32_t deadline = 0, last_activity = 0, backoff = 1000;
    unsigned at_step = 0;
    uint16_t packet_id = 0;
    uint16_t uart_diag, rx_bytes;
    uint8_t have_current = 0, ack_sent = 0, boot_retry = 0;
    int len;
    (void)arg;
    memset(&rx, 0, sizeof rx);
    for (;;)
    {
        previous_state = state;
        n = xStreamBufferReceive(gw_esp_stream, bytes, sizeof bytes, 0);
        if (at_step >= 7 && ((state >= ESP_MQTT_CONNECT && state <= ESP_WAIT_PING) || state == ESP_WAIT_SUBACK) && n)
        {
            Gw_StatusLock();
            for (i = 0; i < n && gw_status.esp_mqtt_probe_used < sizeof gw_status.esp_mqtt_probe; ++i)
                gw_status.esp_mqtt_probe[gw_status.esp_mqtt_probe_used++] = bytes[i];
            Gw_StatusUnlock();
        }
        if (state == ESP_WAIT_AT && at_step == 0 && n)
        {
            /* 限长记录首条AT的原始应答，用于识别波特率或启动模式异常。 */
            Gw_StatusLock();
            for (i = 0; i < n && gw_status.esp_probe_used < sizeof gw_status.esp_probe; ++i)
                gw_status.esp_probe[gw_status.esp_probe_used++] = bytes[i];
            Gw_StatusUnlock();
        }
        /* DMA中断只搬数据，此处在任务中解析AT文本和MQTT二进制。 */
        for (i = 0; i < n; i++)
            EspRx_Feed(&rx, bytes[i]);
        if (state != ESP_RESET_LOW && state != ESP_RESET_HIGH && state != ESP_ERROR &&
            state != ESP_BOOT && state != ESP_WAIT_READY && (rx.error || !Bsp_EspHealthy()))
        {
            state = ESP_ERROR;
            deadline = 0;
        }
        switch (state)
        {
        case ESP_RESET_LOW:
            mqtt_status(0);
            if (!GW_WIFI_SSID[0] || !GW_MQTT_CLIENT_ID[0])
            {
                osDelay(1000);
                break;
            }
            HAL_GPIO_WritePin(ESP_RESET_GPIO_Port, ESP_RESET_Pin, GPIO_PIN_RESET);
            deadline = HAL_GetTick() + 20;
            state = ESP_RESET_HIGH;
            break;
        case ESP_RESET_HIGH:
            if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                memset(&rx, 0, sizeof rx);
                xStreamBufferReset(gw_esp_stream);
                /* 模块仍处于复位状态时清理旧数据，再启动DMA并释放复位。 */
                if (!Bsp_EspRxStart())
                {
                    state = ESP_ERROR;
                    deadline = 0;
                    break;
                }
                HAL_GPIO_WritePin(ESP_RESET_GPIO_Port, ESP_RESET_Pin, GPIO_PIN_SET);
                deadline = HAL_GetTick() + 1500;
                state = ESP_BOOT;
            }
            break;
        case ESP_BOOT:
            if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                /* 启动ROM日志可能产生帧错误并中止RX DMA；进入AT阶段前
                 * 丢弃启动残留并重启接收，不能带着旧错误反复复位模块。 */
                memset(&rx, 0, sizeof rx);
                xStreamBufferReset(gw_esp_stream);
                if (!Bsp_EspRxStart())
                {
                    state = ESP_ERROR;
                    deadline = 0;
                    break;
                }
                at_step = 0;
                boot_retry = 0;
                deadline = HAL_GetTick() + 3500;
                state = ESP_WAIT_READY;
            }
            break;
        case ESP_WAIT_READY:
            /* 原子V2.0固件的ready可能晚于1.5秒，先等启动完成再发送AT。
             * 无ready的兼容固件最多等3.5秒后尝试，接收故障在此统一恢复。 */
            if (rx.ready || (int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                memset(&rx, 0, sizeof rx);
                xStreamBufferReset(gw_esp_stream);
                if (!Bsp_EspHealthy() && !Bsp_EspRxStart())
                {
                    state = ESP_ERROR;
                    deadline = 0;
                }
                else
                    state = ESP_AT;
            }
            break;
        case ESP_AT:
            switch (at_step)
            {
            case 0:
                Gw_StatusLock();
                gw_status.esp_probe_used = 0;
                memset(gw_status.esp_probe, 0, sizeof gw_status.esp_probe);
                Gw_StatusUnlock();
                strcpy(command, "AT\r\n");
                break;
            case 1:
                strcpy(command, "ATE0\r\n");
                break;
            case 2:
                strcpy(command, "AT+CWMODE=1\r\n");
                break;
            case 3:
                strcpy(command, "AT+CIPMUX=0\r\n");
                break;
            case 4:
                strcpy(command, "AT+CIPMODE=0\r\n");
                break;
            case 5:
                len = snprintf(command, sizeof command, "AT+CWJAP=\"%s\",\"%s\"\r\n", GW_WIFI_SSID,
                               GW_WIFI_PASSWORD);
                if (len < 0 || (size_t)len >= sizeof command)
                {
                    state = ESP_ERROR;
                    deadline = 0;
                    continue;
                }
                break;
            case 6:
                snprintf(command, sizeof command, "AT+CIPSTART=\"TCP\",\"%s\",%u\r\n", GW_MQTT_HOST,
                         GW_MQTT_PORT);
                break;
            default:
                state = ESP_MQTT_CONNECT;
                continue;
            }
            rx.ok = 0;
            if (!send_text(command))
            {
                state = ESP_ERROR;
                deadline = 0;
                break;
            }
            deadline = HAL_GetTick() + (at_step == 5 ? 20000 : 5000);
            state = ESP_WAIT_AT;
            break;
        case ESP_WAIT_AT:
            if (rx.ok)
            {
                rx.ok = 0;
                at_step++;
                state = ESP_AT;
            }
            else if (at_step == 0 && rx.ready && !boot_retry)
            {
                /* 部分原子固件启动晚于首条AT；收到ready后仅重试一次，
                 * 避免复位循环。后续仍受5秒超时约束，不能无限重发。 */
                rx.ready = 0;
                boot_retry = 1;
                state = ESP_AT;
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_MQTT_CONNECT:
            Gw_StatusLock();
            gw_status.esp_mqtt_probe_used = 0;
            memset(gw_status.esp_mqtt_probe, 0, sizeof gw_status.esp_mqtt_probe);
            Gw_StatusUnlock();
            packet_size = Mqtt_Connect(packet, sizeof packet, GW_MQTT_CLIENT_ID);
            if (!packet_size)
            {
                state = ESP_ERROR;
                deadline = 0;
                break;
            }
            rx.connack = 0;
            after_send = ESP_WAIT_CONNACK;
            state = ESP_SEND_PROMPT;
            deadline = 0;
            break;
        case ESP_SEND_PROMPT:
            if (!deadline)
            {
                /* 每次MQTT发送单独留存应答，避免连接横幅挤掉PUBACK诊断。 */
                Gw_StatusLock();
                gw_status.esp_mqtt_probe_used = 0;
                memset(gw_status.esp_mqtt_probe, 0, sizeof gw_status.esp_mqtt_probe);
                Gw_StatusUnlock();
                rx.prompt = 0;
                rx.send_ok = 0;
                snprintf(command, sizeof command, "AT+CIPSEND=%u\r\n", (unsigned)packet_size);
                if (!send_text(command))
                {
                    state = ESP_ERROR;
                    break;
                }
                deadline = HAL_GetTick() + 3000;
            }
            if (rx.prompt)
            {
                state = ESP_SEND_BYTES;
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_SEND_BYTES:
            if (!Bsp_EspTx(packet, (uint16_t)packet_size))
            {
                state = ESP_ERROR;
                deadline = 0;
                break;
            }
            deadline = HAL_GetTick() + 5000;
            state = ESP_WAIT_SEND;
            break;
        case ESP_WAIT_SEND:
            /* SEND OK仅证明ESP发送完成，不证明云端接收成功。 */
            if (rx.send_ok)
            {
                last_activity = HAL_GetTick();
                deadline = HAL_GetTick() + 5000;
                state = after_send;
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_WAIT_CONNACK:
            if (rx.connack)
            {
                backoff = 1000;
                last_activity = HAL_GetTick();
                if (GW_MQTT_ECHO_CONFIRM)
                    state = ESP_SUBSCRIBE;
                else
                {
                    mqtt_status(1);
                    state = ESP_ONLINE;
                }
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_SUBSCRIBE:
            if (++packet_id == 0)
                packet_id = 1;
            packet_size = Mqtt_Subscribe(packet, sizeof packet, GW_MQTT_TOPIC, packet_id);
            if (!packet_size)
            {
                state = ESP_ERROR;
                deadline = 0;
                break;
            }
            rx.suback = 0;
            after_send = ESP_WAIT_SUBACK;
            deadline = 0;
            state = ESP_SEND_PROMPT;
            break;
        case ESP_WAIT_SUBACK:
            if (rx.suback == packet_id)
            {
                mqtt_status(1);
                last_activity = HAL_GetTick();
                state = ESP_ONLINE;
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_ONLINE:
            if (!have_current && osMessageQueueGet(gw_cloud_queue, &current, 0, 0) == osOK)
                { have_current = 1; ack_sent = 0; }
            if (have_current)
            {
                if (++packet_id == 0)
                    packet_id = 1;
                /* Flash来源携带持久块号和索引；实时/RAM来源两者为0，不能据此永久去重。 */
                len = snprintf(
                    payload, sizeof payload,
                    "{\"id\":%u,\"seq\":%lu,\"t\":%.1f,\"h\":%.1f,\"block\":%lu,\"index\":%u}",
                    current.sample.node, (unsigned long)current.sample.sequence,
                    (double)current.sample.temperature, (double)current.sample.humidity,
                    (unsigned long)current.block, current.index);
                if (len < 0 || (size_t)len >= sizeof payload)
                {
                    state = ESP_ERROR;
                    deadline = 0;
                    break;
                }
                packet_size =
                    Mqtt_Publish(packet, sizeof packet, GW_MQTT_TOPIC, payload, packet_id);
                if (!packet_size)
                {
                    state = ESP_ERROR;
                    deadline = 0;
                    break;
                }
                rx.puback = 0;
                rx.echo_matched = 0;
                rx.echo_packet_id = 0;
                rx.expected_topic = GW_MQTT_ECHO_CONFIRM ? GW_MQTT_TOPIC : 0;
                rx.expected_payload = GW_MQTT_ECHO_CONFIRM ? payload : 0;
                after_send = ESP_WAIT_PUBACK;
                state = ESP_SEND_PROMPT;
                deadline = 0;
            }
            else if (HAL_GetTick() - last_activity >= 25000)
            {
                if (GW_MQTT_ECHO_CONFIRM)
                {
                    /* 当前ATK模块实测两字节PING路径无回包，使用标准MQTT
                     * 重订阅保活；同主题替换订阅，仍须等匹配SUBACK。 */
                    state = ESP_SUBSCRIBE;
                }
                else
                {
                    packet[0] = 0xc0;
                    packet[1] = 0;
                    packet_size = 2;
                    rx.pong = 0;
                    after_send = ESP_WAIT_PING;
                    state = ESP_SEND_PROMPT;
                    deadline = 0;
                }
            }
            break;
        case ESP_WAIT_PUBACK:
            /* 匹配PUBACK或已校验主题和完整载荷的云端回传后，才允许消费。 */
            if (rx.puback == packet_id || (GW_MQTT_ECHO_CONFIRM && rx.echo_matched))
            {
                ack_sent = 0;
                if (rx.echo_matched && rx.echo_packet_id)
                {
                    /* 云端回传为QoS1时先应答其报文ID，再通知本地消费。
                     * 确认来源是已匹配的云端PUBLISH，绝非SEND OK。 */
                    packet[0] = 0x40;
                    packet[1] = 2;
                    packet[2] = (uint8_t)(rx.echo_packet_id >> 8);
                    packet[3] = (uint8_t)rx.echo_packet_id;
                    packet_size = 4;
                    after_send = ESP_DELIVER;
                    state = ESP_SEND_PROMPT;
                    deadline = 0;
                }
                else
                    state = ESP_DELIVER;
            }
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_DELIVER:
            /* 两个队列分步投递；重试基线通知时不重复发送消费确认。 */
            if (!ack_sent)
            {
                current.success = 1; /* 已取得云端确认；串口发送完成本身不代表上报成功。 */
                if (osMessageQueuePut(gw_ack_queue, &current, 0, 0) != osOK)
                    break;
                ack_sent = 1;
            }
            baseline = current.sample;
            if (osMessageQueuePut(gw_baseline_queue, &baseline, 0, 0) != osOK)
                break;
            Gw_StatusLock();
            gw_status.cloud_count++;
            Gw_StatusUnlock();
            have_current = 0;
            state = ESP_ONLINE;
            break;
        case ESP_WAIT_PING:
            if (rx.pong)
                state = ESP_ONLINE;
            else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_ERROR;
                deadline = 0;
            }
            break;
        case ESP_ERROR:
            mqtt_status(0);
            /* 失败交还路由，避免旧数据永久占用ESP在途槽位。 */
            if (have_current && !ack_sent)
            {
                current.success = 0; /* 失败回交只解除在途占用，由路由保留原始数据。 */
                if (osMessageQueuePut(gw_ack_queue, &current, 0, 0) != osOK) break;
                have_current = 0;
            }
            if (!deadline)
            {
                deadline = HAL_GetTick() + backoff;
                if (backoff < 16000)
                    backoff *= 2;
                /* 网络故障采用1/2/4/8/16秒退避，并保留当前待发记录。 */
            }
            if ((int32_t)(HAL_GetTick() - deadline) >= 0)
            {
                state = ESP_RESET_LOW;
                deadline = 0;
            }
            break;
        default:
            state = ESP_ERROR;
            deadline = 0;
            break;
        }
        /* 只读阶段诊断通过Modbus提供，现场无需接调试器即可定位AT失败位置。 */
        Bsp_EspDiagnostics(&uart_diag, &rx_bytes);
        Gw_StatusLock();
        if (state == ESP_ERROR && previous_state != ESP_ERROR)
            gw_status.esp_failure_state = (uint16_t)previous_state;
        gw_status.esp_state = (uint16_t)state;
        gw_status.esp_at_step = (uint16_t)at_step;
        gw_status.esp_uart_diag = uart_diag;
        gw_status.esp_rx_bytes = rx_bytes;
        Gw_StatusUnlock();
        osDelay(2);
    }
}
