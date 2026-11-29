# STM32 网关上位机实施计划

依据：参考文件/Qt上位机构建指导.md 和用户本轮完整需求。用户已要求自行决定常规技术并直接实现。

技术：现有 Qt 5.14.2 / MinGW 7.3 x64，C++17、Widgets、SerialBus、SerialPort、SQL、Test。Qt5 使用 QModbusRtuSerialMaster；兼容 Qt6 Client 名称。提供 CMake 与本机可用的 qmake 构建。自绘曲线避免额外部署依赖。

1. tests/protocol_test.cpp 先定义解码、去重、重启/回绕和空槽测试；src/protocol.* 实现零起始寄存器解析。观察失败后实现并验证。
2. src/acquisition.* 实现串行异步请求链：390/391、0..39、两笔80槽位；低频诊断。无定时请求堆积，至少4ms间隔；非法地址降级，未知版本提示，超时退避。
3. src/storage.* 独立线程 SQLite 持久队列及本地记录、CSV、参数化事务远程同步；UUID 保持幂等，容量与入口有界。Windows Credential Manager 保存密码。先验证本地与幂等；目标库尚未确认，不假定类型或上传。
4. src/mainwindow.*、src/plot.* 中文界面、状态、配置、曲线和诊断；显式模拟入口与测试标识。统一新样本事件驱动曲线和存储。
5. 构建部署，执行自动化、离屏 UI 冒烟与可执行文件检查。docs/TEST_RESULTS.md 逐项区分软件、模拟和实机。

数据库：仅支持已确认后显式配置的 PostgreSQL / SQLite / ODBC(SQL Server)；现机插件为 QSQLITE/QPSQL/QODBC。其他目标需适配，不能直接假定 MySQL。建表脚本按目标类型交付，不擅自操作现有库。远端真实上传必须确认服务器和数据范围。

风险重点：跨请求快照并非原子；旧固件没有样本tick和年龄，明确标为未知并以电脑观察变化时间估计；网关重启缺少永久启动ID时无法绝对识别，使用模32运行时间估计和低频启动计数辅助；持久缓存满必须报警；断线保留值且失效。
