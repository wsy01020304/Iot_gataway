/* HAL software-I2C OLED driver; init sequence/font follow supplied OLED example. */
#include "oled.h"
#include "main.h"
#include "timebase.h"
#include "OLED_Font.h"
#define OLED_ADDRESS 0x78U /* 七位 I2C 地址为 0x3C，左移并加写方向位后为 0x78。 */
static void scl(GPIO_PinState v){HAL_GPIO_WritePin(OLED_SCL_GPIO_Port,OLED_SCL_Pin,v);} /* 操作 PB8 时钟线；开漏输出置高表示释放，由上拉电阻拉高。 */
static void sda(GPIO_PinState v){HAL_GPIO_WritePin(OLED_SDA_GPIO_Port,OLED_SDA_Pin,v);} /* 操作 PB9 数据线；开漏输出允许从机在应答时拉低。 */
static int clock_high(void)
{
    uint16_t start=Timebase_Micros();uint32_t guard=10000U;scl(GPIO_PIN_SET); /* 释放 SCL 后读取实际电平，兼顾时钟延展和总线故障检测。 */
    while(HAL_GPIO_ReadPin(OLED_SCL_GPIO_Port,OLED_SCL_Pin)==GPIO_PIN_RESET){
        if((uint16_t)(Timebase_Micros()-start)>=200U||--guard==0U)return 0; /* 时钟线持续被拉低超过 200 微秒则判定通信失败。 */
    }
    Timebase_DelayUs(3);return 1;
}
static int stop(void){int ok;sda(GPIO_PIN_RESET);Timebase_DelayUs(3);ok=clock_high();sda(GPIO_PIN_SET);Timebase_DelayUs(3);return ok;} /* SCL 为高时让 SDA 从低变高，产生停止条件；发送完八位后释放 SDA，在第九个时钟读取从机应答。 */
static int start(void){sda(GPIO_PIN_SET);if(!clock_high())return 0;sda(GPIO_PIN_RESET);Timebase_DelayUs(3);scl(GPIO_PIN_RESET);return 1;} /* SCL 为高时让 SDA 从高变低，产生起始条件。 */
static int byte_out(uint8_t byte)
{
    unsigned i;int ack;
    for(i=0;i<8;++i){sda((byte&0x80U)?GPIO_PIN_SET:GPIO_PIN_RESET);Timebase_DelayUs(3);if(!clock_high())return 0;scl(GPIO_PIN_RESET);byte<<=1;} /* 按最高位优先发送八位，每位在 SCL 高电平期间保持稳定。 */
    sda(GPIO_PIN_SET);Timebase_DelayUs(3);if(!clock_high())return 0; /* 发送完八位后释放 SDA，在第九个时钟读取从机应答。 */
    ack=(HAL_GPIO_ReadPin(OLED_SDA_GPIO_Port,OLED_SDA_Pin)==GPIO_PIN_RESET); /* 第九个时钟 SDA 为低表示 ACK，为高表示无应答。 */
    scl(GPIO_PIN_RESET);return ack;
}
static int begin(uint8_t control){return start()&&byte_out(OLED_ADDRESS)&&byte_out(control);} /* 依次发送起始条件、写地址和控制字；0x00 为命令，0x40 为显示数据。 */
static int commands(const uint8_t *data,unsigned count)
{
    unsigned i;if(!begin(0)){(void)stop();return 0;}
    for(i=0;i<count;++i)if(!byte_out(data[i])){(void)stop();return 0;} /* 逐字节发送命令，任一字节无应答就停止并报错。 */
    return stop();
}
static int cursor(uint8_t page){uint8_t c[3];c[0]=(uint8_t)(0xB0U+page);c[1]=0x10;c[2]=0;return commands(c,3);} /* 选择显存页并把列地址归零，每页对应八行像素。 */
int OLED_Init(void)
{
    static const uint8_t init[]={0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0,0x40,0xA1,0xC8,0xDA,0x12,0x81,0xCF,0xD9,0xF1,0xDB,0x30,0xA4,0xA6,0x8D,0x14,0xAF}; /* 依次配置关屏、扫描时钟、64 行复用、方向、对比度、电荷泵，最后开屏。 */
    unsigned page,col;sda(GPIO_PIN_SET);scl(GPIO_PIN_SET);HAL_Delay(100); /* 释放两根总线并等待 100 毫秒，给屏幕上电稳定时间。 */
    if(!commands(init,sizeof(init)))return 0;
    for(page=0;page<8;++page){ /* 清空八页显存，每页 128 字节，对应 128×64 像素。 */
        if(!cursor((uint8_t)page)||!begin(0x40)){(void)stop();return 0;}
        for(col=0;col<128;++col)if(!byte_out(0)){(void)stop();return 0;}
        if(!stop())return 0;
    }
    return 1;
}
int OLED_WriteLine(uint8_t row,const char *text)
{
    uint8_t chars[16];unsigned col,half,x;uint8_t c;int ended=0;
    if(row>=4||!text)return 0; /* 8×16 字体最多显示四行，拒绝越界行号和空字符串指针。 */
    for(col=0;col<16;++col){if(!ended&&text[col]=='\0')ended=1;c=ended?' ':(uint8_t)text[col];chars[col]=(c>=32&&c<=126)?c:'?';} /* 每行补齐 16 字符，短文本后补空格以擦除旧内容；不支持字符用问号。 */
    for(half=0;half<2;++half){ /* 每个字符高 16 像素，分上下两个八像素页写入。 */
        if(!cursor((uint8_t)(row*2U+half))||!begin(0x40)){(void)stop();return 0;}
        for(col=0;col<16;++col)for(x=0;x<8;++x)if(!byte_out(OLED_F8x16[chars[col]-32U][half*8U+x])){(void)stop();return 0;} /* 从字模表取出每个字符的八列数据，并写入当前半页。 */
        if(!stop())return 0;
    }
    return 1;
}
