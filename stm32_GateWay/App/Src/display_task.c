#include "gateway.h"
#include "gateway_config.h"
#include "gw_bsp.h"
#include <stdio.h>
#include <string.h>
#define LCD_CMD (*(volatile uint16_t *)0x6c000000UL)
#define LCD_DATA (*(volatile uint16_t *)0x6c000800UL)
/* FSMC为16位总线，A10映射到CPU字节地址偏移0x800，用于命令/数据选择。 */
typedef enum
{
    LCD_RESET,
    LCD_RESET_WAIT,
    LCD_IDENTIFY,
    LCD_CONFIGURE,
    LCD_SLEEP_OUT,
    LCD_CLEAR,
    LCD_READY,
    LCD_ERROR
} LcdState;
static osMutexId_t lcd_mutex;
/* Hand-coded 5x7 bitmap glyphs, columns low-bit at top. */
static const uint8_t alphabet[26][5] = {{0x7e, 0x11, 0x11, 0x11, 0x7e},
                                        {0x7f, 0x49, 0x49, 0x49, 0x36},
                                        {0x3e, 0x41, 0x41, 0x41, 0x22},
                                        {0x7f, 0x41, 0x41, 0x22, 0x1c},
                                        {0x7f, 0x49, 0x49, 0x49, 0x41},
                                        {0x7f, 9, 9, 9, 1},
                                        {0x3e, 0x41, 0x49, 0x49, 0x7a},
                                        {0x7f, 8, 8, 8, 0x7f},
                                        {0, 0x41, 0x7f, 0x41, 0},
                                        {0x20, 0x40, 0x41, 0x3f, 1},
                                        {0x7f, 8, 0x14, 0x22, 0x41},
                                        {0x7f, 0x40, 0x40, 0x40, 0x40},
                                        {0x7f, 2, 0x0c, 2, 0x7f},
                                        {0x7f, 4, 8, 0x10, 0x7f},
                                        {0x3e, 0x41, 0x41, 0x41, 0x3e},
                                        {0x7f, 9, 9, 9, 6},
                                        {0x3e, 0x41, 0x51, 0x21, 0x5e},
                                        {0x7f, 9, 0x19, 0x29, 0x46},
                                        {0x46, 0x49, 0x49, 0x49, 0x31},
                                        {1, 1, 0x7f, 1, 1},
                                        {0x3f, 0x40, 0x40, 0x40, 0x3f},
                                        {0x1f, 0x20, 0x40, 0x20, 0x1f},
                                        {0x3f, 0x40, 0x38, 0x40, 0x3f},
                                        {0x63, 0x14, 8, 0x14, 0x63},
                                        {7, 8, 0x70, 8, 7},
                                        {0x61, 0x51, 0x49, 0x45, 0x43}};
static const uint8_t digits[10][5] = {
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0, 0x42, 0x7f, 0x40, 0},
    {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31},
    {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3c, 0x4a, 0x49, 0x49, 0x30}, {1, 0x71, 9, 5, 3},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {6, 0x49, 0x49, 0x29, 0x1e}};
static void glyph(char c, uint8_t p[5])
{
    memset(p, 0, 5);
    if (c >= 'A' && c <= 'Z')
        memcpy(p, alphabet[c - 'A'], 5);
    else if (c >= '0' && c <= '9')
        memcpy(p, digits[c - '0'], 5);
    else
        switch (c)
        {
        case 'c':
            p[0] = 0x38;
            p[1] = 0x44;
            p[2] = 0x44;
            p[3] = 0x44;
            p[4] = 0x20;
            break;
        case 'o':
            p[0] = 0x38;
            p[1] = p[2] = p[3] = 0x44;
            p[4] = 0x38;
            break;
        case 'n':
            p[0] = 0x7c;
            p[1] = 8;
            p[2] = p[3] = 4;
            p[4] = 0x78;
            break;
        case 'e':
            p[0] = 0x38;
            p[1] = p[2] = p[3] = 0x54;
            p[4] = 0x18;
            break;
        case 't':
            p[0] = 4;
            p[1] = 0x3f;
            p[2] = 0x44;
            p[3] = 0x40;
            p[4] = 0x20;
            break;
        case 'r':
            p[0] = 0x7c;
            p[1] = 8;
            p[2] = 4;
            p[3] = 4;
            p[4] = 8;
            break;
        case ':':
            p[1] = p[2] = 0x36;
            break;
        case '.':
            p[1] = p[2] = 0x60;
            break;
        case '-':
            p[0] = p[1] = p[2] = p[3] = p[4] = 8;
            break;
        case '/':
            p[0] = 0x20;
            p[1] = 0x10;
            p[2] = 8;
            p[3] = 4;
            p[4] = 2;
            break;
        case '%':
            p[0] = 0x63;
            p[1] = 0x13;
            p[2] = 8;
            p[3] = 0x64;
            p[4] = 0x63;
            break;
        default:
            break;
        }
}
static void reg(uint8_t cmd, const uint8_t *p, unsigned n)
{
    unsigned i;
    LCD_CMD = cmd;
    for (i = 0; i < n; i++)
        LCD_DATA = p[i];
}
static void window(unsigned x, unsigned y, unsigned w, unsigned h)
{
    uint8_t a[4];
    a[0] = (uint8_t)(x >> 8);
    a[1] = (uint8_t)x;
    a[2] = (uint8_t)((x + w - 1) >> 8);
    a[3] = (uint8_t)(x + w - 1);
    reg(0x2a, a, 4);
    a[0] = (uint8_t)(y >> 8);
    a[1] = (uint8_t)y;
    a[2] = (uint8_t)((y + h - 1) >> 8);
    a[3] = (uint8_t)(y + h - 1);
    reg(0x2b, a, 4);
    LCD_CMD = 0x2c;
}
static void text(unsigned y, const char *s, uint16_t color)
{
    unsigned i, x, row, col;
    uint8_t p[5];
    size_t n = strlen(s);
    if (osMutexAcquire(lcd_mutex, 50) != osOK)
        return;
    for (i = 0; i < 20; i++)
    {
        glyph(i < n ? s[i] : ' ', p);
        x = i * 12;
        window(x, y, 12, 16);
        for (row = 0; row < 16; row++)
            for (col = 0; col < 12; col++)
                LCD_DATA =
                    (col < 10 && row < 14 && (p[col / 2] & (1U << (row / 2)))) ? color : 0x0000;
    }
    osMutexRelease(lcd_mutex);
}
static uint16_t chip_id(void)
{
    uint16_t a, b;
    LCD_CMD = 0xd3;
    (void)LCD_DATA;
    (void)LCD_DATA;
    a = LCD_DATA;
    b = LCD_DATA;
    return (uint16_t)(((a & 255) << 8) | (b & 255));
}
static int configure(void)
{
    uint8_t p[16];
    uint16_t id;
    configASSERT(osMutexAcquire(lcd_mutex, 50) == osOK);
    id = chip_id();
    if (id != 0x9341)
    {
        LCD_CMD = 4;
        (void)LCD_DATA;
        (void)LCD_DATA;
        id = (uint16_t)((LCD_DATA & 255) << 8);
        id |= LCD_DATA & 255;
    }
    if (id != 0x9341 && id != 0x8552)
    {
        osMutexRelease(lcd_mutex);
        return 0;
    }
    if (id == 0x9341)
    {
        p[0] = 0x23;
        reg(0xc0, p, 1);
        p[0] = 0x10;
        reg(0xc1, p, 1);
        p[0] = 0x3e;
        p[1] = 0x28;
        reg(0xc5, p, 2);
        p[0] = 0x86;
        reg(0xc7, p, 1);
        p[0] = 0;
        p[1] = 0x18;
        reg(0xb1, p, 2);
        p[0] = 8;
        p[1] = 0x82;
        p[2] = 0x27;
        reg(0xb6, p, 3);
    }
    else
    {
        p[0] = 0x0c;
        p[1] = 0x0c;
        p[2] = 0;
        p[3] = 0x33;
        p[4] = 0x33;
        reg(0xb2, p, 5);
        p[0] = 0x35;
        reg(0xb7, p, 1);
        p[0] = 0x19;
        reg(0xbb, p, 1);
        p[0] = 0x2c;
        reg(0xc0, p, 1);
        p[0] = 1;
        reg(0xc2, p, 1);
        p[0] = 0x12;
        reg(0xc3, p, 1);
        p[0] = 0x20;
        reg(0xc4, p, 1);
        p[0] = 0x0f;
        reg(0xc6, p, 1);
        p[0] = 0xa4;
        p[1] = 0xa1;
        reg(0xd0, p, 2);
        LCD_CMD = 0x21;
    }
    p[0] = id == 0x9341 ? 0x48 : 0;
    reg(0x36, p, 1);
    p[0] = 0x55;
    reg(0x3a, p, 1);
    LCD_CMD = 0x11;
    osMutexRelease(lcd_mutex);
    return 1;
}
void Display_Task(void *arg)
{
    LcdState state = LCD_RESET;
    uint32_t due = 0, last = 0;
    unsigned row = 0, i;
    GwStatus s;
    char line[40];
    int t, h;
    uint8_t lc, rs;
    (void)arg;
    {
        const osMutexAttr_t attr = {"lcd", osMutexPrioInherit, 0, 0};
        lcd_mutex = osMutexNew(&attr);
        configASSERT(lcd_mutex);
    }
    for (;;)
    {
        switch (state)
        {
        case LCD_RESET:
            HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_RESET);
            configASSERT(osMutexAcquire(lcd_mutex, 50) == osOK);
            LCD_CMD = 1;
            osMutexRelease(lcd_mutex);
            due = HAL_GetTick() + 150;
            state = LCD_RESET_WAIT;
            break;
        case LCD_RESET_WAIT:
            if ((int32_t)(HAL_GetTick() - due) >= 0)
                state = LCD_IDENTIFY;
            break;
        case LCD_IDENTIFY:
            state = LCD_CONFIGURE;
            break;
        case LCD_CONFIGURE:
            if (configure())
            {
                due = HAL_GetTick() + 150;
                state = LCD_SLEEP_OUT;
            }
            else
            {
                due = HAL_GetTick() + 2000;
                state = LCD_ERROR;
            }
            break;
        case LCD_SLEEP_OUT:
            if ((int32_t)(HAL_GetTick() - due) >= 0)
            {
                configASSERT(osMutexAcquire(lcd_mutex, 50) == osOK);
                LCD_CMD = 0x29;
                osMutexRelease(lcd_mutex);
                row = 0;
                state = LCD_CLEAR;
            }
            break;
        case LCD_CLEAR:
            configASSERT(osMutexAcquire(lcd_mutex, 50) == osOK);
            window(0, row, 240, 4);
            for (i = 0; i < 960; i++)
                LCD_DATA = 0;
            osMutexRelease(lcd_mutex);
            row += 4;
            /* 分批清屏，每轮只处理4行，随后osDelay让其他任务运行。 */
            if (row >= 320)
            {
                HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_SET);
                state = LCD_READY;
            }
            break;
        case LCD_READY:
            if (HAL_GetTick() - last < 250)
                break;
            last = HAL_GetTick();
            Gw_StatusRead(&s);
            /* 仅短时拷贝状态快照，绘屏期间不持有跨任务的状态锁。 */
            lc = s.lora_seen && last - s.lora_tick < GW_LORA_STALE_MS;
            rs = s.modbus_seen && last - s.modbus_tick < GW_MODBUS_STALE_MS;
            /* RS485靠有效本站请求判断活跃，插线本身无法判定connect。 */
            text(4, "TEMP / HUMIDITY", 0x07ff);
            if (s.have_sample)
            {
                t = (int)(s.latest.temperature * 10);
                h = (int)(s.latest.humidity * 10);
                snprintf(line, sizeof line, "ID:%u T:%s%d.%d C", s.latest.node, t < 0 ? "-" : "",
                         t < 0 ? -t / 10 : t / 10, t < 0 ? -t % 10 : t % 10);
                text(26, line, 0xffff);
                snprintf(line, sizeof line, "H:%d.%d %%", h / 10, h % 10);
                text(48, line, 0xffff);
            }
            else
            {
                text(26, "T:-- C", 0xffff);
                text(48, "H:-- %", 0xffff);
            }
            snprintf(line, sizeof line, "LORA RX: %s", lc ? "connect" : "error");
            text(92, line, lc ? 0x07e0 : 0xf800);
            snprintf(line, sizeof line, "RX:%lu", (unsigned long)s.rx_count);
            text(114, line, 0xffff);
            snprintf(line, sizeof line, "ESP MQTT: %s", s.mqtt_connected ? "connect" : "error");
            text(158, line, s.mqtt_connected ? 0x07e0 : 0xf800);
            snprintf(line, sizeof line, "CLOUD:%lu", (unsigned long)s.cloud_count);
            text(180, line, 0xffff);
            snprintf(line, sizeof line, "RS485: %s", rs ? "connect" : "error");
            text(224, line, rs ? 0x07e0 : 0xf800);
            text(246, "MODBUS RTU SLAVE", 0xffff);
            snprintf(line, sizeof line, "FLASH BLOCKS:%lu", (unsigned long)s.flash_blocks);
            text(290, s.flash_write_inhibited ? "FLASH WRITE LOCKED" : line,
                 s.flash_write_inhibited ? 0xf800 : 0x07ff);
            break;
        case LCD_ERROR:
            if ((int32_t)(HAL_GetTick() - due) >= 0)
                state = LCD_RESET;
            break;
        default:
            state = LCD_RESET;
            break;
        }
        osDelay(5);
    }
}
