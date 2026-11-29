# STM32 LoRa 网关

CubeMX + Keil MDK + FreeRTOS，主控为正点原子精英 V2 的 STM32F103ZET6。

## 打开与配置

1. 打开 `MDK-ARM/gateway.uvprojx`，选择 ARM Compiler 5（本机为 V5.05）。
2. 在 `App/Inc/gateway_secrets.h` 填入 2.4 GHz Wi-Fi 名称、密码、巴法云 MQTT 客户端 ID 和已创建的主题。示例见同目录 `gateway_secrets.example.h`。空配置可编译，ESP 状态保持 `error`。
3. 按 [接线与联调说明](docs/使用说明.md) 接线，再下载生成的 HEX。工程不包含个人网络凭据。

## 已实现

- SX1262 原始 LoRa 点对点，915 MHz、SF7、BW125、CR4/5，兼容参考资料中的 16 字节 DATA/ACK；SPI3 DMA。
- 温湿度合法性检查、错误计数、按节点维护成功上云基线、0.5℃ / 1%RH 死区。
- NOR Flash 4KB 整块缓存、扇区轮转、CRC、最后提交标记、启动恢复；严格满块提交。
- ESP8266 USART3 环形 DMA + IDLE，AT 状态机，MQTT 3.1.1 QoS1；匹配 PUBACK 后消费记录。
- 板载 RS485 的 Modbus RTU 从站，只读快照及 Flash 读出记录镜像。
- ILI9341/ST7789（0x8552）FSMC LCD，自上而下显示温湿度、LoRa、ESP MQTT、RS485；通信状态为 `connect` / `error`。

## 重要行为

4KB 扇区含 32 字节元数据和 127 条各 32 字节的记录。满 127 条才提交 Flash 并进入云端发送流程；没有定时提前刷盘。未满块断电会丢失，低速数据可能长时间不上传，这是严格批量策略的直接结果。

所有通过死区的数据都先进入 Flash 批次，包括联网期间；断网时保留，恢复后按顺序补发。满环时丢弃新数据并计数，不覆盖未消费数据。成功发送整扇区后写消费标记，轮转再次用到时才擦除。启动恢复可重发同扇区内已经上云的部分记录，因此是至少一次投递，业务可用 `block` + `index` 去重。

运行时 Flash I/O 错误采用保留 RAM 批次的恢复接口，提交标记必须回读成功才推进写指针；提交结果不确定时先协调原扇区内容，避免直接重复写入。

写前检查整个扇区是否为空，空扇区跳过擦除；连续3次破坏性写入失败后锁定新增块写入，运行时恢复不会解除保护。任务优先级、磨损故障测试和保护边界见 [任务调度与Flash磨损复查](docs/任务调度与Flash磨损复查.md)。

## 重新生成与验证

```powershell
# 本机 CubeMX，可在 GUI 中打开 gateway.ioc 后生成，也可使用 CLI：
& 'C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeMX/jre/bin/java.exe' -jar 'C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeMX/STM32CubeMX.exe' -q tools/cubemx_generate.txt
python tools/sync_project.py
./tools/test.ps1
./tools/build.ps1
python tools/audit_project.py
python tools/verify_hex.py
```

`sync_project.py` 恢复 USER CODE 任务入口并将 App 源码加入 Keil，保持重复执行结果一致。`tools/generate_ioc.py` 是首次配置的生成辅助程序，日常修改应直接编辑 `gateway.ioc`，不要运行辅助程序覆盖自己的配置。固件库使用 STM32CubeF1 V1.8.6，复制到工程中的 HAL/CMSIS/FreeRTOS 保留原版权声明。

原生 C 测试使用 GCC 和 NOR Flash 模拟器；编译通过不等于板上联调完成。板上验收项目见使用说明，构建与测试记录见 `docs/验证记录.md`。
