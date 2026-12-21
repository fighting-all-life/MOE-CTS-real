# Go2 实机部署工作日志

本地项目位于 `/home/zxm/GO2_sim2real/MOE-CTS-real`。板卡上的对应目录为 `/home/unitree/go2-real`，与 `GO2_REAL.md` 中的 NX 部署路径一致。

按北京时间顺序追加记录。板卡的系统时间显示为 1970 年，日志采用本机时间。首批记录按实际操作顺序补录，后续每完成一步或遇到阻塞就追加时间、操作、结果和待办。日志不保存密码。

## 2026-12-21 10:37 ｜首次补录

已在板卡上编译并检查两个工具的动态链接。尚未运行工具、测试 DDS 通信、切换运动模式或启动策略控制器。

### 1. 登录并检查板卡

通过 `ssh unitree@192.168.123.18` 登录，主机名为 `ubuntu`，工作目录为 `/home/unitree`。登录时跳过了 ROS Foxy / Noetic 选择。

| 检查项 | 实测结果 |
| --- | --- |
| 操作系统 | Ubuntu 20.04.5 LTS |
| 架构与内核 | aarch64，5.10.104-tegra |
| Jetson Linux | R35.3.1 |
| 工具 | 已有 Git、rsync、G++ 和 CMake |
| 上传前可用空间 | 425 GiB |

### 2. 上传项目并校验

确认目标目录尚不存在后，从本地项目根目录执行了以下传输。命令省略了本次 SSH 会话专用的主机密钥文件选项。

```bash
rsync -a --stats --exclude=build real.sh SHA256SUMS tools deploy models README.md GO2_REAL.md LICENSE unitree@192.168.123.18:/home/unitree/go2-real/
```

共传输 42 个普通文件，合计 13,981,552 字节。排除了本机 x86 构建目录，未传输 Git 元数据、编辑器配置和压缩包。

- 本地选定文件与板卡项目文件按相对路径排序后，SHA256 清单的摘要一致，为 `8b8e5b95384b8ac630d639c655432b4d0a9fe16bcc290a4fbcbbddcc9c8a89cc`。
- 在板卡项目目录执行 `sha256sum -c SHA256SUMS`，31K 和 75K 的 ONNX 模型及各自的 deploy.yaml 共四项全部通过。
- 后续执行 `env PATH=/usr/bin:/bin bash real.sh check` 通过，确认上方向键 + Start 对应 31K，下方向键 + Start 对应 75K。只检查了配置，未操作遥控器。

### 3. 检索预装 SDK 和 DDS

先检查默认路径，随后在板卡当前用户可读的根文件系统中搜索，并查询软件包和动态链接缓存。扩大搜索范围后找到了原厂 Go2 SDK。

| 已有组件 | 板卡路径 |
| --- | --- |
| 原厂 Go2 SDK | `/unitree/lib/unitree_go2_sdk/unitree_go2_sdk/` |
| 原厂静态库 | `/usr/local/lib/libunitree_go2_sdk.a` |
| 原厂头文件 | `/usr/local/include/unitree/` |
| DDS | `/usr/local/lib/libddsc.so` 和 `/usr/local/lib/libddscxx.so` |
| Python SDK2 1.0.1 | `/home/unitree/go2-proof-parkour-2cd4578/.venv/lib/python3.8/site-packages/` |

未找到项目所需的 `libunitree_sdk2.a` 和 `motion_switcher_client.hpp`。原厂的 `LowState_.hpp` 位于 `unitree/go2_idl/`，项目引用的是 `unitree/idl/go2/`。因此按用户指定路径单独部署 C++ SDK2，保留原厂文件。

### 4. 独立部署官方 C++ SDK2

板卡访问 GitHub 时出现 `Could not resolve host: github.com`。改在本机临时目录浅克隆官方仓库，再通过 SSH 上传完整仓库，包括 ARM64 预编译库及配套 DDS。

```bash
git clone --depth=1 https://github.com/unitreerobotics/unitree_sdk2.git /tmp/tmp.M7QQS77hxL/unitree_sdk2
rsync -az --stats /tmp/tmp.M7QQS77hxL/unitree_sdk2 unitree@192.168.123.18:/home/unitree/
```

- 板卡 SDK 根目录为 `/home/unitree/unitree_sdk2`。本机临时目录仅用于本次传输。
- 两端 `git rev-parse HEAD` 均为 `b7fec6020eb93d4c059a6edf19905e12a75a8d3d`。板卡执行 `git fsck --no-progress` 通过。
- 直接使用仓库内的 `lib/aarch64/libunitree_sdk2.a`，未执行系统级安装，未覆盖 `/usr/local` 或修改 shell 启动文件。

### 5. 在板卡上编译并验证工具

以下命令可在板卡上复查。新会话重新编译前需再次设置 `SDK_ROOT`，否则 `real.sh` 默认使用 `/usr/local`。

```bash
export SDK_ROOT="$HOME/unitree_sdk2"
cd "$HOME/go2-real"
env PATH=/usr/bin:/bin bash real.sh check
bash real.sh build-readonly
file build/observe build/check_mode
ldd build/observe
ldd build/check_mode
```

两个工具均编译成功，`file` 确认为 ARM aarch64 ELF。两者的 `libddsc.so.0` 和 `libddscxx.so.0` 均解析到 `/home/unitree/unitree_sdk2/thirdparty/lib/aarch64/`，未发现缺失的动态库。没有执行 `release-mode`。

### 待办

1. 确认板卡与运动控制板之间的有线网口和 IPv4 地址，再做只读 DDS 通信验证。当前还没有实测通信结果。
2. 核对 ARM64 版 ONNX Runtime。当前 `real.sh` 指向 GPU 1.16.0，部署文档写的是 CPU 1.23.2，实际可用版本尚未验证。
3. 完整控制器的 `deploy/robots/go2/CMakeLists.txt` 仍直接引用 `/usr/local` 下的 DDS。编译前需让它使用独立 SDK2 及配套 DDS，再验证控制器的动态链接。

## 2026-12-21 10:38 ｜核对剩余部署步骤

对照 GO2_REAL.md 和 real.sh 复核流程，未操作板卡。上述三项待办完成后，仍需按顺序完成以下验收。

4. 在隔离仿真和受保护台架核验关节映射、PD、观测、限幅、站立过渡、遥控器及故障保护，确认急停和原厂控制恢复流程。
5. 现场具备支撑和急停条件后核对控制权，按需交接并复查模式，排除其他低层命令发布者。
6. 在保护条件下分阶段验证 31K 和 75K，结束后按现场流程停机并恢复原厂控制。SSH 断开不会自动交接。

## 2026-12-21 10:39 ｜第 4 步复核和第 6 步检查

板卡 file、ldd 复核通过，observe 和 check_mode 均为 ARM64，DDS 来自独立 SDK2，未运行工具。文档所列软件包中缺 libfmt-dev。已找到 Boost 1.71、yaml-cpp 0.6.2 的静态库，Eigen 3.3.7、spdlog 1.5、CMake 3.16.3 和构建工具已安装。

## 2026-12-21 10:40 ｜第 6 步安装 fmt

板卡 apt-get -s install libfmt-dev 显示仅新增一个包。本机从 Ubuntu Ports 下载 libfmt-dev_6.1.2+ds-2_arm64.deb，传到板卡 ~/src/fmt.deb。两端 SHA256 与板卡 apt-cache 记录一致，执行 sudo dpkg -i fmt.deb 成功，静态库位于 /usr/lib/aarch64-linux-gnu/libfmt.a。

## 2026-12-21 10:41 ｜第 6 步完成，第 7 步下载校验通过

板卡 C++17 测试程序使用 Eigen、spdlog、Boost program_options、yaml-cpp 和 -lfmt 编译链接成功，执行输出 deps true。ONNX Runtime 直链下载过慢，改用微软 GitHub Release API 资产 308474693。ARM64 CPU 1.23.2 压缩包 SHA256 与官方发布摘要一致。

## 2026-12-21 10:41 ｜第 7 步发现兼容性问题

板卡 1.23.2 压缩包校验通过，file 和 ldd 正常，但离线程序在打印版本前触发 CPU 检测警告和 vector 断言，复测退出码 134。板卡在线 CPU 为 0–3，可能 CPU 为 0–7。保留当前电源模式，改测其他 ARM64 CPU 版本。板卡时钟异常导致 tar 时间戳警告。

## 2026-12-21 10:43 ｜第 7 步复测 1.20.1

1.20.1 能打印版本，但创建或执行会话时也出现断言。仅在 ~/src/testinclude 中用单线程头文件副本复测，仍未解决。项目源码未修改。

## 2026-12-21 10:44 ｜第 7 步完成 ｜ARM64 CPU 1.18.1 双模型离线验证通过

采用微软官方 onnxruntime-linux-aarch64-1.18.1.tgz，本机和板卡 SHA256 均为 c1dcd8ab29e8d227d886b6ee415c08aea893956acf98f0758a42a84f27c02851。安装于 /home/unitree/src/onnxruntime-linux-aarch64-1.18.1。file、ldd 和运行时版本均已核对。1.23.2、1.20.1 仍保留在 ~/src 下，未启用。未修改系统库、时间或电源模式。

原项目 OrtRunner 对两个模型均能完成推理，但自动绑定 CPU 5–7 失败。测试副本 ~/src/testinclude/isaaclab/algorithms/algorithms.h 加入 session_options.SetIntraOpNumThreads(1) 后复测无报错。31K、75K 各输入 450 个零，均得到 12 个有限动作值。仅验证加载与离线推理，未验证实时性能。板卡复测命令如下。

```bash
source ~/src/go2-env.sh
cd ~/go2-real
~/src/check_ort models/{31K,75K}/exported/policy.onnx
```

环境脚本设置 SDK_ROOT 和 ORT_ROOT，需在新终端手动加载。第 8 步应把线程设置落实到项目 ARM64 推理代码，并处理 CMake 的独立 SDK 路径。本轮未改项目源码，未执行第 5 步通信测试或启动主控。

## 2026-12-21 10:45 ｜更正安装前的 ONNX Runtime 状态

原先仅按 libonnxruntime.so* 检索，漏掉了已有的 Python 包。板卡 ~/go2-proof-parkour-2cd4578/.venv 的 Python 3.8 包元数据确认已装 onnxruntime 1.18.1。deploy/proof_onnx_controller.py 第 37、178–182 行使用 CPU 推理 depth_encoder.onnx 和 actor.onnx，并显式配置线程数。该虚拟环境中未找到独立 libonnxruntime.so 或 onnxruntime_cxx_api.h。本次补装的是 C++ 开发包，未改动原 Python 项目。

## 2026-12-21 10:50 ｜第 5 步首测与第 8 步开始

板卡 eth10 为 192.168.123.18/24。bash real.sh observe eth10 只读订阅 10 秒，497–501 帧/秒，12 个关节均有数据，gaps=0 nonmonotonic=2 invalid=0，首次未达标。核对两端源文件摘要一致后修改并同步 CMakeLists.txt 和 algorithms.h，使用 SDK_ROOT 选取配套 DDS，ARM64 显式配置推理线程数为 1。已开始板卡原生编译。

## 2026-12-21 10:51 ｜第 5 步重复测试与第 8 步离线推理

原版 observe 连测三轮，每轮 10 秒，分别收到 4995、4998、4992 帧。三轮 gaps 和 invalid 均为 0，但 nonmonotonic 分别为 2、3、7。保留验收标准，另用临时诊断副本记录异常 tick。两端改动文件 SHA256 一致。用正式项目头文件重新编译 ~/src/check_ort_project，31K、75K 均通过 450 维零输入和 12 维有限输出测试，未出现线程亲和性错误。

## 2026-12-21 10:52 ｜第 8 步编译和链接验证通过

在板卡 ~/go2-real 执行 source ~/src/go2-env.sh 和 env PATH=/usr/bin:/bin bash real.sh build，生成 deploy/robots/go2/build/go2_ctrl。首次构建两个源文件均已编译，链接成功，日志位于 ~/src/go2-build.log。系统时间仍是 1970 年，make 报时钟偏差，后续增量编译需注意时间戳。未调整板卡时钟。

file 确认 ARM aarch64，ldd -r 未见库缺失或未解析符号，readelf -d 确认 RPATH 指向 ~/unitree_sdk2/thirdparty/lib/aarch64 和 ~/src/onnxruntime-linux-aarch64-1.18.1/lib。未启动 go2_ctrl，未交接控制权。

## 2026-12-21 10:53 ｜第 5 步结论 ｜通信可用，严格验收未通过

编译结束后用板卡 /tmp/tmp.Qq3CTu2Gqs 中的诊断副本逐字段比较连续 LowState。两轮各 10 秒，重复 tick 分别 2、3 次，5 次对应的消息均相同，未见 tick 倒退。随后原版 observe 再测 10 秒，496–501 帧/秒，gaps=0 nonmonotonic=4 invalid=0，退出码 1。未修改验收逻辑。重复来源尚不确定，后续需对照发布端和接收端消息序号排查。未发送电机命令。

## 2026-12-21 10:53 ｜核对 GPU 环境与推理设备

板卡型号 NVIDIA Orin NX Developer Kit，存在 GPU 设备节点，已装 CUDA Runtime 11.4.298 和 cuDNN 8.6.0。当前使用 CPU 版 ORT 1.18.1，OrtRunner 未注册 CUDA 执行提供器。仅核查，未更换运行库或执行 GPU 性能测试。

## 2026-12-21 11:02 ｜SDK2 版本兼容性复核

板卡 SDK2 提交 b7fec60，CMake 项目版本字段为 2.0.0。再次用 ldd -r 确认主控解析到同一仓库内 ARM64 版 libddsc 和 libddscxx。尚未核实 Go2 固件版本及模式服务兼容性，重复帧原因未确定。

## 2026-12-21 11:04 ｜板卡校时

本机 NTP 已同步。板卡原系统和启动时读取的 rtc1 均为 1970 年，Asia/Shanghai 时区正确，systemd-timesyncd 正在运行但未收到 NTP 响应。未发现项目控制进程。通过 SSH 按本机 Unix 时间校正板卡系统时间，再执行 sudo hwclock --systohc --utc --noadjfile -f /dev/rtc1。读回系统和 RTC 均为 2026-12-21 03:04:38 UTC。未重启、未改动 NTP 配置，断电保持能力未验证。

## 2026-12-21 11:05 ｜校时后复测 DDS

原版 observe 在 eth10 连续三轮各 10 秒收到 4994、4932、4932 帧，nonmonotonic 分别 9、3、2，gaps 和 invalid 均为 0。校正系统时钟后重复现象仍在。项目目录中已无未来时间戳文件。

## 2026-12-21 11:07 ｜DDS 同 tick 消息诊断

在板卡临时目录 /tmp/tmp.Qq3CTu2Gqs 使用独立的 dds_entity.hpp 副本，读取 DDS SampleInfo 的源时间戳和发布者句柄，并比较 LowState 字段。未修改 SDK 或项目。编译期间三轮各 10 秒，重复 tick 分别 15、2、3 次，均无倒退。20 对相邻同 tick 消息的 DDS 源时间戳都不同，未观测到发布者切换。18 对 motor_state 与 CRC 不同，另外 2 对 LowState 相同。不能把相同 tick 直接解释为网络重发或过滤掉。尚不能确定上游 tick 生成机制。网卡 RX errors、dropped 均为 0，不能据此断言全链路无丢包。保持原有验收标准，暂不进入带动力测试。

## 2026-12-21 11:08 ｜校时后重新编译通过

重新编译 State_RLBase.cpp 和 main.cpp 并完成链接，go2_ctrl 时间戳为 2026-12-21 11:08:03 +0800。~/src/go2-build-after-clock.lfAnd0 中不再出现时间戳警告，ldd -r 未发现缺失依赖或符号。未启动控制器。

## 2026-12-21 11:10 ｜核对第 9–11 步手动验证流程

对照 GO2_REAL.md、real.sh、check_mode.cpp、main.cpp 和配置，核实 eth10 对应的交互确认与遥控器按键。笔记本有线网口 enxec1ac35fa9ff，ROS 2 Humble 和 Cyclone DDS RMW 已安装。仅整理命令，未释放控制权或启动主控。当前 DDS 严格验收与台架验收尚未通过。

## 2026-12-21 11:13 ｜NX 网卡入口与 SDK 联合复核

NX eth10 只读抓取 192.168.123.161 发往 192.168.123.18 的 RTPS LowState，搭配临时 build/detail。首批三轮 SDK 重复 0、23、3 次，入口另有同序号报文，未按目的端口区分，未将其计入回调次数。

第二批三轮约 30 秒，详见 nx-lowstate-20261221.log。匹配 4969 + 9953 帧，未见重复 WriterSN，后两轮合并有一次序号跨 10，无法仅据此判断丢包。重复 tick 1、20、6 次，均无倒退。24 对关节位置和 CRC 改变，3 对载荷相同，22 次重复后下一帧 tick 增加 4。入口已存在相同 tick，需从发布端核实 tick 和电机数据采样时序。NX NTP active 但未同步。未修改配置、控制逻辑或验收标准，未启动控制器。

## 2026-12-21 11:25 ｜NX 重复 tick 对 31K / 75K 的影响

**结论**　原始 tick 数值不会直接改变本项目的策略输出。NX 在接收时就能看到同 tick，且这批数据中的 tick 与 IMU 字段同时保持不变。关节位置和速度仍可能更新，应保留最新整帧。尚未从 192.168.123.161 取得固件内部采样时序，无法区分 IMU 采样、转发或发布时的缓存复用。未做动态闭环测试，不能推断运动中 IMU 短暂保持不变一定无影响。

### 数据和控制路径

- 核对本机和 NX 上的主控、观测、推理头文件及模型。SDK2 b7fec60 的 [SubscriptionBase](https://github.com/unitreerobotics/unitree_sdk2/blob/b7fec6020eb93d4c059a6edf19905e12a75a8d3d/include/unitree/dds_wrapper/common/Subscription.h#L31-L49) 每次接收都覆盖 msg_，使用 steady_clock 的回调时间检测超时，默认 1000 ms。连续收到相同旧状态也可能不会超时。[FSMState](deploy/include/FSM/FSMState.h#L23) 使用这个检查请求 Passive。
- [CtrlFSM](deploy/include/FSM/CtrlFSM.h) 标称 1 ms 调度一次。[策略线程](deploy/include/FSM/State_RLBase.h#L36) 依据两份 deploy.yaml 的 step_dt=0.02 调度。[传感器输入](deploy/include/unitree_articulation.h#L21) 取 IMU 角速度、四元数和 12 路 q/dq，速度直接取 dq。策略另有遥控指令、上次动作和历史项。没有按 tick 做差分、去重或计时。
- 独立风险：SDK 回调加锁写 msg_，当前 BaseArticulation::update() 没有持同一把锁读取。主控可能混读两帧。只读推理使用加锁快照，不能排除主控并发风险。带动力前仍需核验一致快照、状态冻结与断联保护、独立急停和受保护台架流程。

### 实验记录

[统计、回放和在线推理原始输出](nx-tick-impact-20261221.log) 与前一轮 [RTPS 记录](nx-lowstate-20261221.log) 分开计数。本轮 90 秒采集、两次约 45 秒在线推理和 10 秒 observe 共 95,194 帧，窗口间不拼接。117 对重复，0 次倒退。117 对 IMU 字段均相同，tick 不同时没有发现相邻 IMU 全字段相同。93 对 dq 有变化，其中有 92 对 q 也有变化，24 对整帧相同。最长同 tick 共三帧。各窗口最长接收间隔和 IMU 数值变化间隔均不超过 7.459 ms。间隔用 NX 本机单调时钟统计，不代表传感器绝对延时。

1. **离线回放**　首段 44,953 帧，实测约 499.55 Hz，关节位置近乎静止。以首帧为起点按 1 ms 更新手柄，每 20 ms 选择最新帧，使用项目的 BaseArticulation、ManagerBasedRLEnv::step、OrtRunner 和动作映射。各模型各条件从 reset 开始，4,500 步中 4 步恰好采到同 tick 后一帧。只将 tick 换成按帧递增的序列，保留其余字段及接收时刻，两个模型全部 450 维观测、12 维原始动作及目标关节角逐项相等。该测试隔离了 tick 字段，未模拟缺失的真实 IMU 读数。
2. **反事实去重**　改为丢弃同 tick 帧，其余流程不变。31K 和 75K 最大目标角差分别约 0.002566 rad、0.000991 rad。动作历史会传播差异。该差值只描述固定传感器轨迹下两种输入处理的输出差异，不能用作实机角度误差或安全界限。两次回放结果一致。
3. **在线只读推理**　两个模型依次运行，各 2,250 步。使用 steady_clock 每 20 ms 获取快照，在内存中处理动作，未运行 FSM 和电机发布线程。31K、75K 分别有 3、2 步取到同 tick 后续帧，跨策略步复用同 tick、没有新包、输入或目标非有限、超过下一周期截止时间均为 0。最大单步计算耗时分别 1.687 ms、2.006 ms。本次仅验证静态环境的只读负载。
4. **复测**　已在本机和 NX 更新 tools/observe.cpp、tools/lowstate_stats.hpp、build/observe 和 GO2_REAL.md。统计中分开相等和倒退，增加单调时间间隔、关节与 IMU 对照，invalid 增加陀螺仪有限值检查。合成数据测试通过。NX 最后一次 bash real.sh observe eth10 共 4,997 帧，gaps=0 nonmonotonic=3 invalid=0，三次均为相等，严格退出码仍为 1。未改控制器、模型、SDK 或固件，未切换模式或发电机命令。

本次 NX 临时目录为 `/tmp/go2-tick.Vj3aTR6u`，内有采集和回放程序、样本及改动前的工具备份。目录可能随重启清理。samples 是本机 ABI 的临时二进制，仅在本次编译环境内使用。可在 NX 上对已有采样离线复核，以下命令不连接 DDS。

```bash
cd ~/go2-real
d=/tmp/go2-tick.Vj3aTR6u
"$d/check" "$d/samples"
"$d/ab" "$d/samples" 31K
"$d/ab" "$d/samples" 75K
```

## 2026-12-21 11:42 ｜L2+A 姿态切换改造

核对本机和 NX 对应源码原始 SHA256 一致。原本只有 Passive → FixStand，增加 Crouch，沿用 FixStand 的第一组中间关节角与 PD，2 秒平滑蹲下并保持。策略中要求运动摇杆回中，退出策略线程后蹲下。姿态过渡期间不接受再次切换或启动策略。保留 L2+B 和超时优先级。将状态机启动推迟到注册完成，退出策略线程标志改为原子变量。首次本机编译发现函数插入位置错误，已修正。

## 2026-12-21 11:44 ｜L2+A 新版已部署到 NX，未执行带动力测试

本机 x64 和 NX ARM64 编译均通过。NX 旧源码和主控备份在 ~/src/go2-crouch.DBET2x/before.tgz，构建日志同目录 build.log。9 个同步文件摘要一致，ldd -r 未见缺库或未解析符号。本机默认 Python 缺 yaml，env PATH=/usr/bin:/bin bash real.sh check 通过。使用本机临时模拟输入和时钟测试实际按键条件、过渡锁定、阻尼优先和 12 个关节的 2100 步蹲下保持轨迹，未接入实际手柄、机器人和策略线程。蹲姿目标、站立增益、运动中退出及负载尚未实机验收。

NX 原无 tmux。Ubuntu arm64 的 tmux 3.0a 包与板卡 apt-cache SHA256 一致，提取到 ~/.local/bin/tmux，-V 通过。登录 NX 后可用 ~/.local/bin/tmux new-session -A -s go2，进入新会话后 cd ~/go2-real 并 source ~/src/go2-env.sh，export IFACE=eth10。断开 tmux 不停止控制进程。仅编译，未释放模式或启动主控。

## 2026-12-21 11:49 ｜核查 go2-proof 拔网线后继续运行的原因

运行手册直接调用 Python。控制器在 NX 上经 DDS 获取状态和遥控输入，未找到项目专用 systemd 服务或明确的后台启动记录。六份非 dry_run 摘要中四次受控趴下、两次因倾角停止，无法证明当时 SSH 连接状态或实际启动方式。本次只读检查，未运行策略。

## 2026-12-21 14:20 ｜整理完整实机操作手册

在本地项目根目录编写 [fullReal.md](fullReal.md)，区分笔记本、NX 和 tmux 终端，覆盖部署、只读检查、台架验收、交接、按键、停机、断线及故障排查。26 个 Bash 代码块经 bash -n 校验，本地链接和 real.sh check 通过。未在 NX 执行部署或控制命令，当前固件的恢复流程仍需现场核实。
