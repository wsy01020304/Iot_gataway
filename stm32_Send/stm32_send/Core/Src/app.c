#include "app.h"
#include "main.h"
#include "app_config.h"
#include "lora_radio.h"
#include "oled.h"
#include <stdio.h>
#include <string.h>
typedef struct {
    AckSession session; /* 当前发送事务：保存待确认数据、重试次数和 ACK 状态。 */
    DHT11Reading reading; /* 最新采集读数；正在重试的帧仍使用事务内保存的旧读数。 */
    uint32_t next_sample, generation, used_generation, sequence, finished_at; /* 采样时刻、样本代号、已使用样本代号、事务序号及结束时刻。 */
    uint32_t last_radio_recover, last_oled_recover; /* 记录故障恢复时刻，避免连续重初始化占满主循环。 */
    uint8_t sensor_seen, sensor_valid, radio_ready, oled_ready, started_attempt; /* 记录传感器有效性、外设就绪状态和已启动的发送次数。 */
    char last_lines[4][17]; /* 缓存四行文字，每行最多 16 个字符及一个结束符。 */
} AppContext;
static AppContext app;
static AppSnapshot snapshot;
static int active(void){return app.session.state==ACK_TX||app.session.state==ACK_WAIT||app.session.state==ACK_RETRY;} /* 发射、等待 ACK 和重试间隔均属于同一笔未结束事务。 */
const char *App_StatusText(void)
{
    if((app.sensor_seen&&!app.sensor_valid)||!app.radio_ready)return "error"; /* 传感器无效或无线模块未就绪时优先显示错误。 */
    if(app.session.state==ACK_SUCCESS)return "success"; /* 只有收到匹配 ACK 后才显示发送成功。 */
    if(app.session.state==ACK_ERROR)return "error";
    return "waiting"; /* 尚未确认成功或最终失败时显示等待。 */
}
const AppSnapshot *App_GetSnapshot(void)
{
    snapshot.state=app.session.state;snapshot.sequence=app.session.packet.sequence;
    snapshot.attempts=app.session.attempts;snapshot.sensor_valid=app.sensor_valid;
    snapshot.radio_ready=app.radio_ready;snapshot.oled_ready=app.oled_ready;snapshot.reading=app.reading;
    return &snapshot; /* 返回调试用状态快照，便于检查外设和事务状态。 */
}
static void render(void)
{
    char lines[4][17];unsigned row;int t;
    if(!app.oled_ready||app.session.state==ACK_TX)return; /* Open ACK RX promptly after TxDone. */ /* 屏幕故障时跳过刷新；发射期间不刷屏，以便及时切换到 ACK 接收。 */
    if(app.sensor_valid){
        t=app.reading.temperature_x10;
        (void)snprintf(lines[0],17,"Temp:%d.%d C",t/10,t<0?-(t%10):t%10); /* 将十分之一摄氏度拆成整数和小数显示，并限制缓冲区长度。 */
        (void)snprintf(lines[1],17,"Humi:%u.%u %%",(unsigned)(app.reading.humidity_x10/10U),(unsigned)(app.reading.humidity_x10%10U)); /* 将十分之一相对湿度百分数转换为一位小数。 */
    }else{(void)snprintf(lines[0],17,"Temp:--.- C");(void)snprintf(lines[1],17,"Humi:--.- %%");}
    (void)snprintf(lines[2],17,"LoRa: %s",App_StatusText());
    if(app.sensor_seen&&!app.sensor_valid)(void)snprintf(lines[3],17,"DHT11: error");
    else if(!app.radio_ready)(void)snprintf(lines[3],17,"Radio: error");
    else if(app.session.state==ACK_ERROR)(void)snprintf(lines[3],17,"ACK/TX: error");
    else (void)snprintf(lines[3],17,"#%lu %u/3",(unsigned long)app.session.packet.sequence,(unsigned)app.session.attempts);
    for(row=0;row<4;++row)if(strcmp(lines[row],app.last_lines[row])!=0){ /* 仅更新内容变化的行，减少软件 I2C 的阻塞时间。 */
        if(!OLED_WriteLine((uint8_t)row,lines[row])){app.oled_ready=0;app.last_oled_recover=HAL_GetTick();break;} /* 显示通信失败后标记离线，由主循环稍后重试初始化。 */
        strcpy(app.last_lines[row],lines[row]); /* 写入成功后再更新缓存，避免把失败写入误当作已显示。 */
    }
}
static void settle(AckState before)
{
    AckState after=app.session.state;
    if(after!=before&&(after==ACK_RETRY||after==ACK_SUCCESS||after==ACK_ERROR)){
        if(app.radio_ready&&!Radio_Standby())app.radio_ready=0; /* 重试等待或事务结束时让无线模块回到待机。 */
        if(after==ACK_SUCCESS||after==ACK_ERROR)app.finished_at=HAL_GetTick(); /* 记录结果出现的时间，保证成功或错误文字有保持时间。 */
    }
}
static void radio_failure(void)
{
    AckState before=app.session.state;app.radio_ready=0;app.last_radio_recover=HAL_GetTick(); /* 保存原状态并标记无线故障，交给统一重试流程处理。 */
    AckSession_Failure(&app.session,HAL_GetTick());settle(before);
}
static void rearm_ack(void)
{
    uint32_t elapsed=HAL_GetTick()-app.session.started_ms;
    if(elapsed>=ACK_TIMEOUT_MS){AckState before=app.session.state;AckSession_Failure(&app.session,HAL_GetTick());settle(before);}
    else if(!Radio_Receive(ACK_TIMEOUT_MS-elapsed))radio_failure(); /* 只使用原窗口剩余时间，错误包不能延长 ACK 截止时间。 */
}
static void service_radio(void)
{
    uint8_t frame[TELEMETRY_FRAME_SIZE],size=0;RadioEvent event;AckState before=app.session.state;
    AckSession_Poll(&app.session,HAL_GetTick());settle(before); /* 先处理软件超时，再处理硬件事件，避免接受已经过期的确认。 */
    if(!app.radio_ready||app.started_attempt!=app.session.attempts||(app.session.state!=ACK_TX&&app.session.state!=ACK_WAIT))return; /* 只服务已真正启动且仍处于收发阶段的当前发送尝试。 */
    event=Radio_Poll(frame,&size);before=app.session.state; /* 读取并清除无线 IRQ，取得收发事件和可能收到的帧。 */
    if(event==RADIO_FAULT){radio_failure();return;}
    if(event==RADIO_TX_DONE&&app.session.state==ACK_TX){
        AckSession_TxDone(&app.session,HAL_GetTick()); /* 本地发射完成只进入等待确认状态，此时还不能判定成功。 */
        if(!Radio_Receive(ACK_TIMEOUT_MS))radio_failure(); /* 立即打开 1500 毫秒接收窗口，等待接收端回 ACK。 */
    }else if(event==RADIO_RX_DONE&&app.session.state==ACK_WAIT){
        /* A long I/O operation must not turn an expired transaction into success. */
        AckSession_Poll(&app.session,HAL_GetTick());
        if(app.session.state==ACK_WAIT&&!AckSession_Receive(&app.session,frame,size))rearm_ack(); /* 校验 ACK；不匹配则重新接收，但保持原超时截止时间。 */
    }else if(event==RADIO_BAD_PACKET&&app.session.state==ACK_WAIT)rearm_ack();
    else if(event==RADIO_TIMEOUT)AckSession_Failure(&app.session,HAL_GetTick());
    settle(before);
}
static void start_attempt(void)
{
    uint8_t frame[TELEMETRY_FRAME_SIZE];AckState before;
    if(app.session.state!=ACK_TX||app.started_attempt==app.session.attempts)return; /* 同一次尝试只启动一次硬件发射，防止每轮主循环重复发送。 */
    app.started_attempt=app.session.attempts; /* 记下已启动的尝试编号，重试次数增加后才允许再次启动。 */
    if(!app.radio_ready){app.radio_ready=(uint8_t)Radio_Init();app.last_radio_recover=HAL_GetTick();}
    before=app.session.state;
    if(!app.radio_ready||!Telemetry_Encode(frame,&app.session.packet)||!Radio_Send(frame)){ /* 按固定协议编码，再交给无线驱动发送；任一步失败均走重试。 */
        radio_failure();return;
    }
    app.session.started_ms=HAL_GetTick(); /* 以实际启动后的时刻作为本次发射计时起点。 */
    settle(before);
}
void App_Init(void)
{
    memset(&app,0,sizeof(app)); /* 清空应用状态，序号及样本代号从本次上电重新累计。 */
    app.oled_ready=(uint8_t)OLED_Init();app.radio_ready=(uint8_t)Radio_Init(); /* 分别初始化屏幕和无线模块，保存各自是否就绪。 */
    app.last_radio_recover=HAL_GetTick();app.last_oled_recover=HAL_GetTick();
    app.next_sample=HAL_GetTick()+APP_SENSOR_STARTUP_MS; /* 给 DHT11 留出上电稳定时间后再开始首次采样。 */
    render();
}
void App_Process(void)
{
    uint32_t now;TelemetryPacket packet;
    service_radio();now=HAL_GetTick(); /* 每轮优先处理无线事件，缩短发射完成到接收 ACK 的切换延迟。 */
    if(app.session.state!=ACK_TX&&(int32_t)(now-app.next_sample)>=0){ /* 采样到期且不在发射时读取传感器；差值比较兼容毫秒计数回绕。 */
        app.sensor_valid=(DHT11_Read(&app.reading)==DHT11_OK);app.sensor_seen=1;++app.generation; /* 记录本次采样是否有效，并递增样本代号。 */
        app.next_sample=HAL_GetTick()+APP_SAMPLE_PERIOD_MS; /* 从本次采样结束后安排下一次采样，间隔约两秒。 */
    }
    now=HAL_GetTick();
    if(!active()&&app.sensor_valid&&app.generation!=app.used_generation&& /* 仅在事务空闲且出现新的有效样本时准备下一笔发送。 */
       (app.session.state==ACK_IDLE||(uint32_t)(now-app.finished_at)>=APP_RESULT_HOLD_MS)){ /* 上一笔结果至少保持 500 毫秒，避免屏幕提示一闪而过。 */
        packet.type=TELEMETRY_DATA;packet.node=APP_NODE_ID;packet.sequence=++app.sequence; /* 为新事务分配序号；同一事务的所有重试共用此序号。 */
        packet.temperature_x10=app.reading.temperature_x10;packet.humidity_x10=app.reading.humidity_x10; /* 将最新读数复制进待发帧，之后重试不再改动该笔数据。 */
        app.used_generation=app.generation;app.started_attempt=0;AckSession_Begin(&app.session,&packet,now); /* 标记样本已使用，并启动首次发送尝试。 */
    }
    start_attempt();now=HAL_GetTick();
    if(!app.radio_ready&&!active()&&(uint32_t)(now-app.last_radio_recover)>=APP_RADIO_RECOVERY_MS){ /* 无事务进行时，按三秒间隔尝试恢复无线模块。 */
        app.radio_ready=(uint8_t)Radio_Init();app.last_radio_recover=HAL_GetTick();
    }
    if(!app.oled_ready&&app.session.state!=ACK_TX&&(uint32_t)(now-app.last_oled_recover)>=3000U){ /* OLED 离线后每三秒重试，避开发射阶段。 */
        app.oled_ready=(uint8_t)OLED_Init();app.last_oled_recover=HAL_GetTick();memset(app.last_lines,0,sizeof(app.last_lines)); /* 重新初始化屏幕后清空文字缓存，确保四行都能重新写入。 */
    }
    render();
}
