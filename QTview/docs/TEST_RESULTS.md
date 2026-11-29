# 验证记录

日期：2026-10-29（Asia/Shanghai）。依据实际输出，不代表全部验收完成。

## 软件自动测试

`./scripts/test.ps1`：协议9项、存储4项、界面4项QTest结果均通过（含各套init/cleanup，共11个功能测试方法）。原始结果为 protocol-tests.txt、storage-tests.txt、ui-tests.txt。

- 协议：32位高字在前；负温度；湿度0/100%；空槽、多节点；寄存器长度和越界拒绝；基础镜像有效标志；重复样本；序号归1；tick回绕；运行时间跳变；启动计数与tick相关重启只处理一次。
- 存储：参数化事务、同UUID本地去重、CSV同源、销毁重建存储对象后缓存保留、目标不可连接后补传、远端已存在同UUID但本地未确认时重试不增行；未经确认目标在Storage边界禁用同步。
- 界面/模拟：3个节点含负温度、湿度0/100%；重复轮询只产生一次新样本事件；暂停绘图时后台序号继续增长；实际生成本地缓存。
- 重启相关回归先复现失败再修复，见 restart-regression-red.txt 和 config-regression-red.txt；不是最终失败项目。
- 离屏界面测试出现字体目录及propagateSizeHints警告。已加载本机字体并人工检查截图；额外运行原生Windows平台部署程序退出码0。不是干净日志零警告的声称。

## 构建部署

Qt5.14.2 / MinGW7.3 x64，qmake Release构建通过，最终build-log无编译警告。CMake未安装/未执行，CMakeLists交付但不能称CMake验证通过。

windeployqt在现机报Unable to find the platform plugin；scripts/deploy.ps1改用确定路径复制Qt DLL、Windows插件、SQL插件和MinGW运行库，qt.conf设置插件目录。部署程序在PATH仅Windows/System32、无QT_PLUGIN_PATH条件下运行成功，见deployment-test.txt、ui-deployed-native.png。未在另一台干净电脑测试。

## COM4 实机只读测试

未打开COM5，未写寄存器，未改固件或网络设置。

1. 8秒轮询读取390/391、0..39、400..479、480..559及低频诊断，真实应答扩展版本512（0x0200）/16槽，见hardware-probe.txt。
2. 初始观察节点1，序号966，温度22.6℃，湿度31.0%；后续序号967/968。基础区LoRa、MQTT当时均为1。不同请求独立快照，不宣称原子采样。
3. 完整界面另一次真实运行：观察节点1、序号976、22.2℃、31.0%RH、接收tick2794446、首次年龄97300ms、电脑UTC时间2026-10-29T08:27:06.829Z，已持久化到build/hardware-data/observed.sqlite。hardware-cache.txt只读核对1行、1个唯一UUID、1个唯一节点/序号/tick/会话组合。simulated=0。
4. 此时数据已经陈旧，界面正确显示“数据超时”并灰显，LoRa近期无有效数据，RS485仍正常、MQTT未连接，见ui-hardware.png。未人为关闭发送端，不能替代“停发送端”测试。
5. 两个进程尝试COM4，第二个未能打开并提示串口占用等原因，见occupancy-attempt.txt。占用者是本项目测试进程，不是实际XCOM。
6. hardware_tests：向不存在的从站247查询，确认TimeoutError；向从站1读地址600，确认ProtocolError及异常码02。3项QTest通过，含初始化和清理，见hardware-tests.txt。此测试仅手动执行，不纳入默认软件测试脚本。

真实样本只保存到本项目隔离本地缓存，尚未写入用户Navicat目标。模拟数据在其他隔离目录中且标为simulated=1，不混充真实数据。

## 未执行 / 未验收

- computer-use初始化失败（Windows sandbox helper setup refresh错误），未能查看Navicat；数据库类型/版本/目标/权限未确认，未建用户目标库表，也未通过Navicat查询核对。
- 实际目标数据库的真实采集入库、重复提交、断库恢复、进程重启自动补传：SQLite软件测试已验证核心路径；用户实际目标未验收。存储对象重建测试不等于远端真实库完整进程重启验收。
- PostgreSQL / SQL Server实际服务器、驱动依赖、事务/锁超时未实测；MySQL未实现（现机无QMYSQL，需要按实际目标补齐）。
- 拔插USB与自动重连、人为停止发送端、断开Wi-Fi后持续RS485采集：需要用户配合物理操作，未执行。
- 旧固件非法扩展地址兼容分支、未知扩展版本界面提示已实现但未用旧固件/可控RTU从站执行端到端测试。非法地址异常本身已实测。
- 百万条容量满、磁盘满、进程强杀、电源丢失、持续高负载、超时不返回的第三方数据库驱动：未压力验收。
- Windows安全凭据API已实现，但未保存任何用户密码做实测。

没有删除任何用户数据库、记录或测试数据；本地测试产物保留，清理前由用户决定。

## 2026-10-29 新增：NetWork注册登录

- 用户指定新建连接名NetWork，按本机部署选择SQLite独立库，路径项目data/NetWork.sqlite；没有访问或修改mywork/Vmware/wsy/Mall业务数据库。
- computer-use更新后可列出和查看Navicat；但新建SQLite连接弹窗的文字输入未生效，已请用户手动填连接名、SQLite3类型和路径。当前尚未创建成功；不将其写成完成。
- AuthTest：4项通过（含init/cleanup，2个功能测试），正确/错误密码、重复账号、恶意账号输入、不同盐/哈希、600000参数、存储对象重建后登录、失败锁定、数据库不可用。
- AuthUiTest：3项通过（含init/cleanup，1个完整流程），确认密码不一致拒绝、注册、错误密码拒绝、正确密码接受。使用临时库，无正式测试账号。原有三套测试复跑通过。
- login.png为新登录界面截图；正常交互入口必须登录。未提供真实用户密码，正式库首次注册仍待用户操作。
- 新版本Release构建通过，部署程序已更新；sql/network-init.sql包含采集与账号表，sql/network-verify.sql不展示哈希内容。
- NetWork实际建库、Navicat建表、版本和写权限核对、真实目标入库、目标断库补传和真实进程重启验收：等待连接创建后继续，不能声称已通过。

新增认证代码已独立只读复核，未发现严重阻塞；已补入deploy.ps1复制network.ini，避免重新部署丢失目标路径。更新后独立部署登录预览退出码0，见auth-deployment-test.txt。

## 2026-10-29 NetWork实际入库续验

用户已在Navicat完成新库连接。已通过computer-use执行建表SQL并核对版本3.45.0/必需表2张。使用此前缓存的真实样本（节点1/序号976/22.2℃/31.0%RH，原UTC接收时间08:27:06.829Z）完成NetWork写入、进程重启补传与同UUID重复提交。Navicat核对total_rows=1、unique_uuid=1。详见NETWORK_ACCEPTANCE.md及network-*.txt。本次COM4在线尝试因串口枚举为空失败，不能列为通过；等待用户接入硬件。

## 17:27 最终在线补验

硬件已接入，COM4真实采集退出码0：38次快照、5个新样本（节点1/序号59..63），断库时继续查询并缓存，重启后补传清空pending。Navicat刷新核对6行/6个唯一UUID（含旧样本1行），重复提交未增行。Qt exe已打开登录界面。详见NETWORK_ACCEPTANCE.md最终追加段与network-offline/online/replay日志。物理停发送端/断Wi-Fi/USB拔插场景仍未执行。
