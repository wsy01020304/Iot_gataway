# NetWork 数据库验收（2026-10-29）

目标：用户指定新建连接NetWork，SQLite本机文件 data/NetWork.sqlite。无远端服务器、无数据库密码，不读取既有业务连接凭据。文件由用户在Navicat新建；computer-use在Navicat查询编辑器执行network-init.sql，3条SQL均成功：采集表、索引、账号表。没有DROP、ALTER、DELETE，没有修改或清理原有业务库。

Navicat查询 sqlite_version()=3.45.0，必需表数=2；SQLite是嵌入式引擎，3.45.0为Navicat使用的引擎版本，不是独立服务器版本。建表成功验证本机文件的写权限。

通过正式Qt Storage类的验收进程，使用此前电脑已实际观察并持久化的真实样本（不是模拟样本）：

| 字段 | 值 |
|---|---|
| record_uuid | 5711d9a2-4371-4c5e-8e71-6435a6a40e00 |
| 节点 | 1 |
| 序号 | 976 |
| 温度 | 22.2℃ |
| 湿度 | 31.0%RH |
| tick | 2794446ms |
| 当次观察年龄 | 97300ms |
| 原始电脑UTC接收时间 | 2026-10-29T08:27:06.829Z |
| simulated | 0 |

此样本已陈旧，不能冒充当前在线实时测量。验收入库时间为本次上传时刻，电脑接收时间未改成上传时间。

验证路径：
1. network_validation cached-offline：目标切为不存在的测试路径，真实历史观察记录进入独立验收缓存，pending=1，未同步。见network-cached-offline.txt。
2. 进程退出，再以network_validation online启动：重新打开同一缓存，pending=1→0，synced=1，写入NetWork成功。见network-online.txt。没有通过Navicat模拟逐条录入。
3. network_validation replay：只将该验收缓存重新标记待同步，保留同一UUID并再次提交；唯一约束去重，NetWork仍1行。见network-replay.txt。没有删除或修改NetWork中的已入库记录。
4. computer-use在Navicat执行SELECT，核对节点、序号、温湿度、tick、年龄、原始接收时间、simulated=0；total_rows=1、unique_uuid=1。查询保留在Navicat窗口。

用户账号表已建成，未为正式库创建任何默认账号、密码或测试用户。首次账号应由用户在程序注册页自行创建。密码派生/注册/登录测试仅在临时库执行，见auth-tests.txt、auth-ui-tests.txt。

本次在线COM4采集尝试失败：串口枚举为空，无COM4/COM5；network-offline.txt记录views=0/fresh=0，退出码6，不把这一项算通过。已请用户接好网关、USB转RS485并关闭串口助手。当前在线采集与断库同时运行、插拔USB重连、停止发送端和断Wi-Fi仍需要硬件接入后验证。

验收辅助程序源文件：tests/network_validation.cpp / .pro。offline模式为COM4只读采集，其他模式不打开串口。replay只改独立验收缓存，不改目标测量。程序不创建/擦除网关Flash，不写Modbus寄存器，不自动打开COM5。

## 17:27 在线复测已通过

用户接入硬件后，重新检测到COM4。最新network-offline.txt：views=38、fresh=5、退出码0；8秒内识别节点1真实序号59..63，非模拟。目标故意不可用时pending增长到5，lost=0，串口继续查询。随后关闭进程并以online模式重新启动，pending=5→0，synced=6（含此前真实历史记录），退出码0。replay再次以相同UUID提交，退出码0。

computer-use在Navicat刷新同一SELECT结果，6条记录、6个唯一UUID；其中新增序号59..63，温度22.8/22.5/22.3/22.2/22.2℃、湿度32.0%RH，电脑UTC接收时间09:27:34..09:27:42，与Qt采集日志对应。此前“串口未接入”“应答超时”均为阶段记录，不能掩盖；本段为接线完成后的最终在线结果。

已按用户要求打开deploy/QTGateway.exe，桌面窗口标题为“NetWork · 温湿度网关登录”。首次注册留给用户输入密码，未自动操作登录认证。后续选择COM4手动连接持续采集。

仍未执行：主动拔插USB恢复、人工停发送端、人工断Wi-Fi等物理场景；不影响本次已验证的真实采集入库与断库缓存/补传/UUID幂等结果。
