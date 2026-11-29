# STM32F103C8T6 温湿度 LoRa 发送端

已实现 DHT11 温湿度采集、OLED 显示、SX1262 数据发送和接收端 ACK 确认。Keil 工程：`MDK-ARM/stm32_send.uvprojx`；CubeMX 配置：`stm32_send.ioc`；固件：`MDK-ARM/stm32_send/stm32_send.hex`。

## 使用与显示

- 上电初始化 OLED/LoRa，并等待 DHT11 稳定，之后约每 2 秒采样一次。短暂发射期间避免读传感器或刷新屏幕，以尽快进入 ACK 接收；等待 ACK 期间继续采样。
- OLED 第1行显示温度，第2行显示湿度，第3行显示发送状态，第4行显示序号/重试次数或错误来源。
- `waiting`：发射或等待 ACK；`success`：收到本次数据的匹配 ACK；`error`：三次尝试仍失败，或传感器/无线模块异常。TxDone 不会直接显示 success。
- DHT11 校验/读取失败时显示 `--.-` 和 `DHT11: error`，不会发送旧读数充当新数据。
- 每次 ACK 等待 1500ms，最多3次发送，重试数据保持不变。终态至少保留约500ms，再处理期间采集到的最新样本。
- 模块初始化失败会重试；OLED 未应答也会定期尝试重新初始化。没有接收端回应时，最终显示 error 属于预期结果。

```text
Temp:25.0 C
Humi:60.0 %
LoRa: success
#1 1/3
```

## 最终接线

所有模块与 STM32 共地，LoRa/OLED/DHT11 使用3.3V。DHT11 DATA、OLED SCL/SDA 需外部上拉到3.3V（模块已有上拉则不重复添加）。

| 模块信号 | STM32/接线 | 配置 |
|---|---|---|
| DHT11 DATA | PA1 | 开漏输出，初始高；4.7～5.1kΩ外部上拉 |
| OLED SCL / SDA | PB8 / PB9 | 软件I²C开漏输出，保留参考8×16字体 |
| LoRa NSS | PA4 | 软件片选，初始高 |
| LoRa SCK / MISO / MOSI | PA5 / PA6 / PA7 | SPI1 Mode0，9MHz |
| LoRa BUSY | PB0 | 输入，无上下拉 |
| LoRa RESET | PB1 | 低有效，程序执行复位后拉高 |
| LoRa DIO1（模块脚13） | PB10 | EXTI10上升沿，优先级1 |
| **LoRa RXEN（模块脚6）** | **PB11** | 新增；初始低，ACK接收期间高 |
| **LoRa DIO2（模块脚8）** | **连接模块TXEN（脚7）** | SX1262自动控制发射开关，不接MCU |
| UART1 TX / RX | PA9 / PA10 | 115200，8N1；与USB串口RX/TX交叉连接 |
| 指示灯 | PC13 | 初始高 |
| SWDIO / SWCLK | PA13 / PA14 | 下载调试 |

PB2～PB7留空，PB8/PB9专供OLED，避免被屏幕遮挡的引脚连接其他模块。烟雾传感器已删除，ADC1不启用。DIO3不配置为TCXO控制，参考模块使用普通32MHz晶振。LoRa的ANT连接匹配频段的天线，所有GND焊盘接地。

**ACK需要接收功能：必须补上RXEN→PB11和DIO2→TXEN这两处接线。** LoRa使用能支撑发射瞬态电流的3.3V电源，不接5V；正常启动BOOT0保持低。MCU时钟按外部8MHz晶振×9配置为72MHz。

## 接收端配合

双方默认915MHz / SF7 / BW125kHz / CR4/5 / 私有同步字0x1424 / 显式包头 / PHY CRC开启 / 标准IQ / 前导码8。发射功率14dBm。配置集中在 `Core/Inc/app_config.h`；ACK时间/次数在 `Core/Inc/ack_session.h`。

DATA/ACK是固定16字节二进制帧，不是字符串。接收端校验后，约25ms再回传具有相同节点号、序号和温湿度的ACK，见 [ACK_PROTOCOL.md](docs/ACK_PROTOCOL.md)。接收端可复用本工程协议编解码，状态机参考 `examples/ack_receiver.c.example`。接收端实际引脚和HAL适配需按其硬件调整；本目录Keil工程仅编译发送端。

## 源码与重新生成

- `Core/Src/app.c`：采样调度、状态显示、ACK事务调度。
- `dht11.c` / `timebase.c`：DHT11时序及TIM2微秒时间基准。
- `oled.c` / `Core/Inc/OLED_Font.h`：HAL软件I²C显示；字体来自所提供参考代码。
- `telemetry_protocol.c` / `ack_session.c`：协议校验、匹配ACK、超时和重试。
- `lora_radio.c` / `sx126x_hal_stm32.c`：射频配置、收发、IRQ及SPI/BUSY超时。
- `Drivers/SX126x`：Semtech官方驱动，保留原始版权与Clear BSD许可说明。

CubeMX重新生成后，使用Python 3.9及以上运行：

```text
python scripts/sync_project.py
```

脚本恢复USER CODE接入并把自定义源文件加入Keil工程，重复运行不会添加重复调用或源文件。业务C文件不会由该脚本覆盖。TIM2在main.c的USER CODE区启动，再调用App_Init；主循环调用App_Process，EXTI回调只通知驱动，不在中断中执行SPI。

固件库为STM32CubeF1 v1.8.6（HAL v1.1.10 / CMSIS Device v4.3.5），已复制必要依赖到Drivers，本机CubeMX缓存也已准备。使用现有Keil工程不依赖原目录的 `_extract`。OLED已移植到HAL，不要把原标准外设库示例整套加入工程，以免GPIO初始化冲突。

## 验证与联调

主机测试使用MinGW GCC：`powershell -File tests/run_tests.ps1`。重生成脚本测试：`python tests/test_sync_project.py`。Keil编译日志位于 `MDK-ARM/build.log`。

软件测试和编译不等于实物验证。烧录后先确认OLED温湿度，再让匹配接收端回ACK观察success；关闭接收端应在三次尝试后显示error；断开DHT11 DATA应显示传感器错误。检查接线、天线和电源后再发射。当前未进行实物烧录、屏幕观测或端到端射频联调。
