# STM32 温湿度网关 Qt 上位机

Windows x64 / C++17 / Qt Widgets。只读 Modbus RTU 功能码03，不修改固件，不实现 MQTT 客户端。

## 运行

双击 `deploy/QTGateway.exe`。选择 USB 转 RS485 实际串口，默认115200、8N1、从站1、周期200ms、超时500ms。关闭 XCOM 等占用程序后连接。程序启动不自动选择或打开串口；COM5有额外误选确认，不设置DTR/RTS。

串口打开≠网关应答。界面显示“RS485 通信正常”才说明收到合法应答。LoRa只代表10秒内有效数据，MQTT取寄存器2，不提供虚构的独立Wi-Fi状态。数据年龄超过10秒保留数值并标记超时。曲线暂停不停止通信；滚轮或放大/缩小控制时间窗，取消跟随可查看固定时间窗。

模拟必须显式勾选或使用 `QTGateway.exe --simulate`；真实模式不自动变成模拟。模拟记录 `simulated=1`，默认禁止同步到目标库。

## 本机实际构建

检测到 Qt 5.14.2 `C:/Qt/Qt5.14.2/5.14.2/mingw73_64`，匹配 MinGW 7.3 x64 `C:/Qt/Qt5.14.2/Tools/mingw730_64/bin`。系统PATH里的另一套GCC8.1不能混用。Qt5对应 `QModbusRtuSerialMaster`，Qt6编译使用 `QModbusRtuSerialClient`。SerialBus、SerialPort、SQL、Test均已安装。图表采用QPainter，无Qt Charts部署要求。

未在已检查的PATH、Program Files/CMake和QtCreator中发现CMake；本次实际使用qmake编译通过，不声称执行过CMake构建。

在PowerShell项目根目录执行：

```powershell
./scripts/build.ps1
./scripts/test.ps1
./scripts/deploy.ps1
```

也可在 Qt Creator 打开 `QTGateway.pro`，选择 Qt5.14.2 MinGW64 kit。

已安装CMake的环境可执行（此路径本次未验证）：

```powershell
cmake -S . -B cmake-build -G "MinGW Makefiles" -DCMAKE_PREFIX_PATH=C:/Qt/Qt5.14.2/5.14.2/mingw73_64
cmake --build cmake-build -j4
ctest --test-dir cmake-build --output-on-failure
```

## 数据库配置

先在Navicat确认连接名称、数据库产品和版本、服务器/端口、目标库、权限。存在多个候选目标时由用户指定。远端需确认服务器和上传范围。此项目没有猜测或改动任何既有Navicat数据库。

1. 根据实际类型，在已确认的目标中执行 `sql/sqlite.sql`、`sql/postgresql.sql` 或 `sql/sqlserver.sql`，新建独立表 `qt_gateway_observations`。脚本不DROP或ALTER已有对象；若同名对象已存在，先检查结构，勿直接覆盖。可由数据库管理员创建独立库；程序不擅自创建远程数据库。
2. SQLite填写独立本地目标文件绝对路径（不要选择内部缓存 observed.sqlite）；PostgreSQL填写服务器、端口、库名、用户；SQL Server填写已配置64位ODBC DSN名称。ODBC仅支持SQL Server方言，不代表任意ODBC数据库。
3. 输入密码，可选保存到Windows凭据库。密码不写入QSettings、源码或日志。未保存时仅当前进程内存可用。凭据按驱动/服务器/端口/数据库/用户组合隔离。
4. 点击“测试连接”只测试连接，不创建表、不上传。勾选“启用自动入库”后点击“应用配置”开始同步。取消写入开关立即停止后续远端同步（已经提交的事务不能撤回）。关闭后仍持续本地记录；下次应用配置恢复补传。程序重启恢复已应用的开关和已确认目标，并从Windows凭据库读取密码，继续补传；若密码未保存，请重新输入。
5. 远端真实上传前勾选确认目标及字段范围；默认不上传模拟记录。仅采集字段进入表，不上传日志、凭据或私钥。
6. 用 `sql/verify.sql` 在Navicat核对 node_id、sequence_no、temperature、humidity、received_utc，以及UUID唯一性。

现机有 QSQLITE、QODBC、QPSQL，没有 QMYSQL。MySQL目标需要匹配Qt5.14.2/MinGW64的QMYSQL插件及客户端库，并适配SQL后再验收；本项目不把MySQL当默认目标。PostgreSQL需要部署匹配位数的libpq及其依赖；SQL Server需要安装64位ODBC驱动并配置DSN。两种远端驱动仅提供代码路径，尚未对实际目标验证。SQLite部署和自动测试已验证。

## 记录口径、容量和退出

内部缓存位于 `%LOCALAPPDATA%/GatewayTools/QTGateway/observed.sqlite`，日志面板显示实际路径。`--data-dir <目录>` 可指定隔离测试目录。SQLite WAL + FULL事务用于持久记录。唯一UUID在首次观察时产生，后续重试保持相同；远端唯一约束负责幂等。目标提交成功后才标记本地已同步。CSV和数据库读取同一份观察记录，没有第二套去重规则。

上位机一次运行包含采集分段（会话UUID）。节点、序号、tick变化用于识别新样本；发送端序号归1仍能识别。模32运行时间比较识别tick回绕，运行时间跳变与低频启动计数辅助判断网关重启。固件没有永久启动ID，因此断电重启且观察值恰好完全相同等情况无法保证判定。重连不清空去重状态；显式重新开始采集建立新会话，可能再次观察到相同网关快照，这是新会话的观察记录。

基础兼容固件没有样本tick/年龄：保存NULL，界面明确标注“年龄估计”，按电脑首次观察变化后的经过时间估计，不能宣称发送端采样时间。电脑接收时间统一UTC；tick仅本次启动毫秒计数。多笔寄存器不是原子同步快照。

日志2000行，诊断800行，曲线每节点3600点且最多16节点，存储入口256任务。内部库最多100万条且最多131072页（默认4KiB页约512MiB），WAL自动检查点并设置8MiB保留目标。达到容量或磁盘失败明确报警并累加丢失计数，不自动删除历史；应先导出并由用户制定保留策略。CSV导出使用独立线程的只读SQLite连接，每次只允许一项导出，不占用持久化写入线程。

远端断开采用1~16秒重试间隔；正常同步每100ms一条，约10条/秒。高于此速率会积压，受本地容量限制。数据库操作在独立线程创建和使用连接。退出先停止串口新任务，排队处理缓存任务，最多等待5秒；异常驱动若不响应超时，则保留已持久化记录并写shutdown-warning.txt，未确认入口数写入QSettings。不会无限等待或强行销毁运行中的QThread。正常退出不会把未同步记录删掉。

RS485只提供最新快照。200ms查询不等于200ms采样，中间LoRa样本可能覆盖；CSV只能称为电脑实际观察到的数据。Flash未消费块不包含RAM，不能当全部积压记录数。没有写寄存器、Flash擦除或全量历史下载入口。

## 验证与已知未完成部分

详见 `docs/TEST_RESULTS.md`、自动测试文本、`docs/hardware-probe.txt` 和两张界面截图。真实COM4已取得0x0200/16槽应答，节点1真实样本已进入独立本地缓存；未向未知远端上传。

computer-use运行时在加载Navicat前报Windows沙箱初始化错误，重置后仍失败，无法通过Navicat确认目标或查询核对。实际Navicat目标、版本、权限、建库建表与真实远端入库验收仍待完成。未执行的物理断线、暂停发送端、断Wi-Fi测试不算通过。

Qt库使用动态链接；发布给其他人前按Qt相应许可证履行声明与源码/替换库等义务。部署目录随附现机Qt许可证文本（如可用）。


## NetWork 注册与登录（新增）

正常启动先显示登录页，首次使用选择“注册新账号”。账号3–32位英文字母、数字、下划线，不区分大小写；密码12–128字符，需要确认两次。没有默认账号，也没有为正式库预设测试账号。注册成功后回到登录页，成功登录后显示当前用户并进入监控。

账号保存在NetWork库的gateway_users表：随机16字节盐、PBKDF2-HMAC-SHA256、600000次、32字节密码哈希；不存明文。连续5次失败锁定30秒；数据库不可用时拒绝登录。密码处理与SQL在独立线程，UI显示等待状态。参考OWASP密码存储建议：https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html 。

network.ini 的 database/file 指定本机NetWork.sqlite文件；亦可用 --network-db <路径>。当前工作站配置为项目data/NetWork.sqlite，不传输远端数据。换电脑或移动文件后需调整此路径。正常启动默认数据库位于程序目录NetWork.sqlite；请先在Navicat新建独立SQLite3连接NetWork，执行sql/network-init.sql。SQL不覆盖或删除既有表。sql/network-verify.sql核对账号结构、版本和采集行，查询不展示盐或哈希内容。

登录成功后当前工作站自动启用NetWork采集目标，使用同一持久缓存去重和补传。CLI串口诊断与独立测试程序不提供账号安全隔离。拥有本机数据库文件修改权限的人可以改库，因此本功能为本机应用门禁，不能视为服务器端权限控制；未增加角色、管理员后门或明文找回密码。

账号测试与UI注册登录流程使用临时目录，测试账号不写正式库。正式库首次账号由用户注册。Navicat建库和目标实测若尚未完成，以最新TEST_RESULTS追加记录为准。

## 当前 NetWork 已建立

NetWork本机连接与两张表已在Navicat创建并核对。正式账号仍由用户首次注册，无默认密码。已有一条此前真实观察的样本通过Qt驱动补传入库（不是当前实时值），并在Navicat核对去重。后续状态以 docs/NETWORK_ACCEPTANCE.md 为准；历史TEST_RESULTS里的“待建库”是阶段记录。
