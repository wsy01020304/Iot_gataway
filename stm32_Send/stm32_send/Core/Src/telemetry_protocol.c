#include "telemetry_protocol.h"
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);} /* 16 位整数按低字节在前写入，避免结构体对齐差异。 */
static uint16_t get16(const uint8_t *p){return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));} /* 从小端字节序恢复 16 位整数。 */
uint16_t Telemetry_Crc16(const uint8_t *data,size_t size)
{
    uint16_t crc=0xFFFFU;size_t i;unsigned bit; /* CRC16-CCITT-FALSE 初值为 0xFFFF。 */
    for(i=0;i<size;++i){crc^=(uint16_t)((uint16_t)data[i]<<8);for(bit=0;bit<8;++bit){crc=(crc&0x8000U)?(uint16_t)((crc<<1)^0x1021U):(uint16_t)(crc<<1);}} /* 逐字节高位优先计算 CRC，多项式为 0x1021，无反射且无最终异或。 */
    return crc;
}
int Telemetry_Encode(uint8_t *out,const TelemetryPacket *p)
{
    unsigned i;
    if(!out||!p||(p->type!=TELEMETRY_DATA&&p->type!=TELEMETRY_ACK))return 0; /* 拒绝空指针及协议未定义的消息类型。 */
    out[0]=0x54;out[1]=0x48;out[2]=1;out[3]=p->type;put16(out+4,p->node); /* 偏移 0～5：TH 帧头、版本 1、消息类型和小端节点号。 */
    for(i=0;i<4;++i)out[6+i]=(uint8_t)(p->sequence>>(8U*i)); /* 偏移 6～9：32 位序号，低字节在前。 */
    put16(out+10,(uint16_t)p->temperature_x10);put16(out+12,p->humidity_x10); /* 偏移 10～13：温度乘 10 的有符号值和湿度乘 10 的无符号值。 */
    put16(out+14,Telemetry_Crc16(out,14));return 1; /* 对前 14 字节计算 CRC，放在最后两字节，整帧共 16 字节。 */
}
int Telemetry_Decode(TelemetryPacket *p,const uint8_t *data,size_t size)
{
    uint16_t raw;unsigned i;
    if(!p||!data||size!=TELEMETRY_FRAME_SIZE)return 0; /* 解码前必须保证输入恰好是完整的 16 字节帧。 */
    if(data[0]!=0x54||data[1]!=0x48||data[2]!=1||(data[3]!=TELEMETRY_DATA&&data[3]!=TELEMETRY_ACK))return 0; /* 检查帧头、版本及 DATA/ACK 类型，拒绝无关数据。 */
    if(get16(data+14)!=Telemetry_Crc16(data,14))return 0; /* 先校验应用层 CRC，通过后才读取业务字段。 */
    p->type=data[3];p->node=get16(data+4);p->sequence=0;
    for(i=0;i<4;++i)p->sequence|=(uint32_t)data[6+i]<<(8U*i); /* 逐字节恢复小端序号，避免未对齐的 32 位内存读取。 */
    raw=get16(data+10);p->temperature_x10=(raw&0x8000U)?(int16_t)((int32_t)raw-65536L):(int16_t)raw; /* 显式还原负数温度，按 16 位二进制补码解码。 */
    p->humidity_x10=get16(data+12);return 1;
}
int Telemetry_MatchesAck(const TelemetryPacket *p,const TelemetryPacket *ack)
{
    return p&&ack&&p->type==TELEMETRY_DATA&&ack->type==TELEMETRY_ACK&&p->node==ack->node&&p->sequence==ack->sequence&&p->temperature_x10==ack->temperature_x10&&p->humidity_x10==ack->humidity_x10; /* ACK 必须同时匹配类型、节点、序号和两项读数，不能只核对序号。 */
}
