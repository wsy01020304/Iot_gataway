# 实时网关与连接恢复 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. 本次用户已要求直接执行；原地修改，无 Git 仓库，不创建提交。

**Goal:** 解除4KB写盘对实时上云和Modbus的限制，并核对发送端协议及连接故障恢复。

**Architecture:** Edge更新实时节点快照，Storage单独拥有RAM实时/离线环形队列及FlashRing。在线数据直接发送，最多连续3条实时数据后穿插1条历史数据；只在云端确认后消费相应来源。离线RAM达到127条才整块提交，网络恢复后不足127条也可直接补发。RS485读取最新节点快照，与云端消费无关。

**Tech Stack:** STM32 HAL、CMSIS RTOS2、FreeRTOS、Keil ARMCC5、主机GCC回归测试。

**Spec:** 用户本次批准的上一条实时转发方案及本文件；Qt不在范围内。

## Global Constraints
- 保留温度-40..80、湿度0..100校验及0.5℃/1%死区，成功云端确认才更新基线。
- 全部等待有超时并让出CPU；DMA、总线互斥及ISR保护沿用现有规范。
- Flash仍使用上8MB、2048个4KB扇区，127条/块；不擦除未消费块、不因超时写半满块。
- RAM掉电可丢失，Flash恢复允许块内重复；新增有限队列满须明确计数。
- 保留旧Modbus寄存器，新增多节点快照和数据年龄；不编写Qt。

## Review Focus
- 离线不足127条后恢复网络，必须可立即补发。
- 实时与历史交错时，旧确认不得消费新在途数据；失败不能误更新基线。
- Flash故障和满环不得阻止在线数据及Modbus实时查询。
- 发送端重启/重试、IRQ遗漏和RX状态丢失必须正确恢复，不能伪造connect。
- Wi-Fi断开、模块自重启、AT超时及MQTT空闲阶段必须进入有界恢复。

### Task 1: 路由与有限RAM环形队列
Files: App/Inc/gw_route.h, App/Src/gw_route.c, tests/test_route.c, tools/test_route.ps1.
- [ ] 先写测试：单条在线立即可取、离线126条不写盘但恢复可取、127条写盘、实时3:1历史公平、错误token不消费、失败保留、满队列不覆盖。
- [ ] GCC观察失败后实现Route_Init/Offer/Next/Complete/Flush；FlashRing格式不变。
- [ ] 执行tools/test_route.ps1并核对通过。

### Task 2: 集成、实时Modbus及协议
Files: gateway.h/c, esp_task.c, modbus_task.c, docs/RS485实时协议.md, tools/sync_project.py生成的Keil组。
- [ ] Storage单拥有路由，状态恢复/擦写不再决定实时数据是否可发；ESP成功/失败均返回带token结果。
- [ ] Edge即时更新16节点快照，保持旧实时寄存器；新增400起的节点快照寄存器。
- [ ] 测试失败/重连时在途数据不遗失、不重复确认，并运行全部测试。

### Task 3: LoRa和ESP连接审查
Files: lora_task.c, esp_rx.c/h, esp_task.c及相应真实任务仿真。
- [ ] 对照参考文件发送端代码，针对证实的问题先写复现测试，再修复。
- [ ] 覆盖收发射频切换、IRQ/接收状态恢复、模块ready/断网/空闲应答。
- [ ] 运行所有主机测试、工程审计、Keil编译和HEX校验；实机结果单独记录，不能用仿真替代。

## Execution ledger
- 用户已批准方案并要求“干活吧”，采用当前对话直接实现。
