#include "esp_rx.h"
#include <string.h>
#include <stdlib.h>
static void parse_mqtt(EspRx *r, uint8_t byte)
{
    uint8_t packet[512];
    int n = Mqtt_Feed(&r->mqtt, byte, packet, sizeof packet);
    if (n < 0)
    {
        r->error = 1;
        return;
    }
    if (n == 4 && packet[0] == 0x20 && packet[1] == 2)
    {
        /* bit0为Session Present，不能把它当作连接返回码。
         * 巴法云实测返回20 02 01 00；兼容此会话标志，但保留位必须为0，
         * 返回码非0仍拒绝连接。当前上报队列始终以本地Flash及PUBACK为准。 */
        if ((packet[2] & 0xfeU) == 0 && packet[3] == 0)
            r->connack = 1;
        else
            r->error = 1;
    }
    else if (n == 4 && packet[0] == 0x40 && packet[1] == 2)
        /* 此处保存确认ID，是否匹配在ESP任务的WAIT_PUBACK状态判断。 */
        r->puback = (uint16_t)((packet[2] << 8) | packet[3]);
    else if (n == 2 && packet[0] == 0xd0 && packet[1] == 0)
        r->pong = 1;
    else if (n == 5 && packet[0] == 0x90 && packet[1] == 3)
    {
        if (packet[4] <= 1 && (packet[2] || packet[3]))
            r->suback = (uint16_t)((packet[2] << 8) | packet[3]);
        else
            r->error = 1;
    }
    else if (n > 0 && (packet[0] & 0xf0U) == 0x30)
    {
        size_t off = 1, topic_size, payload_size;
        const uint8_t *topic;
        uint16_t id = 0;
        unsigned qos = (packet[0] >> 1) & 3U;
        do { } while (packet[off++] & 0x80U); /* Mqtt_Feed已校验变长头。 */
        if (qos > 1 || (size_t)n - off < 2)
        {
            r->error = 1;
            return;
        }
        topic_size = (size_t)((packet[off] << 8) | packet[off + 1]);
        off += 2;
        if (!topic_size || topic_size > (size_t)n - off)
        {
            r->error = 1;
            return;
        }
        topic = packet + off;
        off += topic_size;
        if (qos == 1)
        {
            if ((size_t)n - off < 2 || !(packet[off] || packet[off + 1]))
            {
                r->error = 1;
                return;
            }
            id = (uint16_t)((packet[off] << 8) | packet[off + 1]);
            off += 2;
        }
        payload_size = (size_t)n - off;
        /* 只确认非保留、主题和整条JSON完全相同的云端回传。
         * 错节点/序号/块号/索引或旧保留消息都不能推进Flash读指针。 */
        if (!(packet[0] & 1U) && r->expected_topic && r->expected_payload &&
            strlen(r->expected_topic) == topic_size &&
            memcmp(topic, r->expected_topic, topic_size) == 0 &&
            strlen(r->expected_payload) == payload_size &&
            memcmp(packet + off, r->expected_payload, payload_size) == 0)
        {
            r->echo_packet_id = id;
            r->echo_matched = 1;
        }
    }
}
/* AT text and binary +IPD are distinct parser states; binary may contain CR/LF. */
void EspRx_Feed(EspRx *r, uint8_t byte)
{
    char *end;
    unsigned long count;
    if (r->ipd)
    {
        /* IPD长度内全部视为二进制，载荷里的换行不能当作AT行结束。 */
        parse_mqtt(r, byte);
        r->ipd--;
        return;
    }
    if (byte == '>')
    {
        r->prompt = 1;
        return;
    }
    if (r->used >= sizeof r->line - 1)
    {
        r->error = 1;
        r->used = 0;
        return;
    }
    r->line[r->used++] = (char)byte;
    r->line[r->used] = 0;
    if (byte == ':' && r->used >= 7 && strncmp(r->line, "+IPD,", 5) == 0)
    {
        count = strtoul(r->line + 5, &end, 10);
        if (*end != ':' || !count || count > 65535)
        {
            r->error = 1;
        }
        else
            r->ipd = (uint32_t)count;
        r->used = 0;
        return;
    }
    if (byte == '\n')
    {
        if (strstr(r->line, "SEND OK"))
            r->send_ok = 1;
        else if (strcmp(r->line, "OK\r\n") == 0 || strcmp(r->line, "OK\n") == 0)
            r->ok = 1;
        else if (strcmp(r->line, "ready\r\n") == 0 || strcmp(r->line, "ready\n") == 0)
            r->ready = 1;
        if (strstr(r->line, "ERROR") || strstr(r->line, "FAIL") || strstr(r->line, "CLOSED") ||
            strstr(r->line, "WIFI DISCONNECT"))
            r->error = 1;
        r->used = 0;
    }
    else if (byte == '\r' && r->used == 1)
        r->used = 0;
}
