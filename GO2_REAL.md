# Go2 EDU 真机部署与策略启动

适用于本仓库的 31K 和 75K 双策略控制器。首次部署选择一台控制端，完成对应平台的准备后，依次执行第 1 至 6 节。已经编译好的机器从[日常启动](#日常启动)开始。每段命令执行成功后再继续，尤其要逐项确认控制权。

| 控制端 | 项目位置 | 有线网口 | ONNX Runtime 1.23.2 |
|---|---|---|---|
| Ubuntu 笔记本，x86_64 | `~/GO2_sim2real/MOE-CTS-real` | 本机示例 `enxec1ac35fa9ff` | Linux x64 CPU |
| Jetson Orin NX，ARM64 | `~/go2-real` | NX 到运动控制板的内部网口 | Linux aarch64 CPU |

两端使用相同的安装和启动命令，架构和目录由下方变量选择。同一台 Go2 只允许一个低层控制端。切换到 NX 前，先按现场规程安全结束笔记本上的控制程序。

## 选择控制端

### A. Ubuntu 笔记本

在笔记本终端执行。确认输出为 `x86_64`，然后进入第 1 节。

```bash
uname -m
export PROJECT="$HOME/GO2_sim2real/MOE-CTS-real"
export IFACE=enxec1ac35fa9ff
export ORT_ARCH=x64
cd "$PROJECT"
```

### B. Jetson Orin NX

先在笔记本把本次修改后的源码、脚本和模型传到 NX。使用 NX 的 SSH 登录地址，首次部署选择空目录。下面用 tar 通过 SSH 传输，排除笔记本构建产物。

```bash
cd ~/GO2_sim2real/MOE-CTS-real
read -rp 'NX 的用户名@主机地址：' NX
ssh "$NX" 'mkdir -p ~/go2-real'
tar --exclude=build -czf - real.sh SHA256SUMS tools deploy models README.md GO2_REAL.md | ssh "$NX" 'tar -xzf - -C ~/go2-real'
ssh "$NX"
```

登录后，后续命令均在 NX 的 Bash 终端执行。核对架构、系统版本及 Jetson Linux 版本。

```bash
uname -m
cat /etc/os-release
head -n 1 /etc/nv_tegra_release
export PROJECT="$HOME/go2-real"
export ORT_ARCH=aarch64
cd "$PROJECT"
```

预期架构为 `aarch64`，即 ARM64。本文以 JetPack 6.x、Ubuntu 22.04 为参考，实际 NX 尚未验证。若系统或库版本不同，以第 4 节的目标机编译和动态库检查结果为准。[NVIDIA JetPack 6.2 说明](https://developer.nvidia.com/embedded/jetpack-sdk-62)

## 1. 安装 C++ 版 Unitree SDK2

在选定的控制端执行。先检查是否已有厂商预装的 SDK，尤其是 NX。

```bash
ls -l /usr/local/include/unitree/dds_wrapper/robots/go2/go2.h \
  /usr/local/lib/libunitree_sdk2.a /usr/local/lib/libddsc.so /usr/local/lib/libddscxx.so
```

首次安装时提示文件不存在属于预期。先安装构建依赖。

```bash
sudo apt update
sudo apt install -y git wget build-essential cmake python3-yaml iproute2 file \
  libboost-all-dev libyaml-cpp-dev libeigen3-dev libfmt-dev libspdlog-dev
mkdir -p ~/src
```

已有完整且兼容的 SDK 时直接进入第 2 节。若 NX 已有厂商定制版本，先核实安装路径和版本，避免覆盖。全新环境执行以下命令，SDK2 根据本机架构选择预编译库。[宇树 SDK2](https://github.com/unitreerobotics/unitree_sdk2) · [构建选项](https://github.com/unitreerobotics/unitree_sdk2/blob/main/CMakeLists.txt)

```bash
cd ~/src
git clone https://github.com/unitreerobotics/unitree_sdk2.git
cd unitree_sdk2
cmake -S . -B build -DBUILD_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build -j2
sudo cmake --install build
sudo ldconfig
```

## 2. 校验项目，编译通信和模式管理工具

```bash
cd "$PROJECT"
env PATH=/usr/bin:/bin bash real.sh check
bash real.sh build-readonly
file build/observe build/check_mode
```

四个模型与配置文件的校验均应成功，最后应显示以下绑定。

```text
up + Start -> 31K
down + Start -> 75K
```

两个工具都应是本机架构的 ELF 可执行文件。若出现 `empty` 或权限错误，先检查编译输出并重新执行 `build-readonly`。该步骤无需 ONNX Runtime。虽然构建命令叫 `build-readonly`，生成的模式工具也支持会改变机器人状态的 `release-mode`。

## 3. 选择有线网口，只读验证通信

笔记本接 Go2 EDU 开发口，配置同网段且未占用的 IPv4 地址。本机的 `192.168.123.99` 属于笔记本。NX 使用出厂内部控制网络，保留原有路由。两端都按设备资料填写运动控制板 IP。

```bash
ip -br -4 addr
ip route
read -rp 'Go2 运动控制板 IP：' BOARD
ip route get "$BOARD"
```

确认 `dev` 是通往控制板的有线网口，`src` 是当前控制端的地址。看到 `local ... dev lo` 时检查是否误填了自己的 IP。若走 Wi-Fi 或 VPN，先修正路由。按实际输出填写网卡名。

```bash
read -rp '上一步 dev 后的有线网卡名：' IFACE
export IFACE
cd "$PROJECT"
bash real.sh observe "$IFACE"
```

工具订阅 `rt/lowstate` 约 10 秒。每秒 `samples/s` 应大于 0，`tick` 递增，`q:` 后有 12 个关节角。最后应显示 `gaps=0 nonmonotonic=0 invalid=0`。异常时先排查网口、路由及机器人状态。

### 如何判断重复 tick 的影响

`observe` 仍按严格递增标准退出。它独立于主控，`nonmonotonic` 等于 `equal_tick` 与 `backwards` 之和。即使只有一次相等，退出码也为 1。主控收到消息后更新最新状态，31K 和 75K 每 20 ms 读取一次，均不使用 `tick` 计算动作。不要按 `tick` 去重，可能丢掉新的关节值。

| 只读统计 | 如何解读 |
|---|---|
| `max_repeat_run` | 最长连续相等次数。1 表示同一个 tick 最多出现两帧 |
| `equal_identical`、`equal_q_changed`、`equal_dq_changed` | 相邻同 tick 中，全部字段相同、任一关节位置变化、任一关节速度变化的对数。后两项可重叠 |
| `equal_imu_unchanged`、`other_imu_unchanged` | 分别统计 tick 相等、tick 不同时 IMU 全部字段相同的对数 |
| `max_rx_gap_ms`、`max_tick_change_gap_ms`、`max_imu_change_gap_ms` | 从首帧起按本机单调时钟统计接收、tick 变化、IMU 数值变化的最长间隔，含结束前未更新的时间。无法据此测量传感器的绝对延迟 |

`gaps` 只统计整段约 1 秒没有收包的窗口。`invalid` 检查 12 路 q、dq 和 IMU 四元数、角速度是否为有限值。若接收或 IMU 更新间隔达到 20 ms，可能跨过整个策略周期，需要另查。20 ms 是本项目的策略周期，不能用作安全放行阈值。即使消息不断到达，SDK 的接收超时检查也无法识别反复发布旧状态的情况。

## 4. 下载 ONNX Runtime，编译主控

使用所选平台的 `ORT_ARCH`。当前 [OrtRunner](deploy/include/isaaclab/algorithms/algorithms.h) 使用默认 CPU 推理。NX 显式设置 `ORT_ROOT`，覆盖 [real.sh](real.sh) 默认的 aarch64 GPU 1.16.0 路径。下载的是含 C++ 头文件和动态库的开发包。[官方 1.23.2 下载列表](https://github.com/microsoft/onnxruntime/releases/expanded_assets/v1.23.2)

```bash
cd ~/src
ORT_PACKAGE="onnxruntime-linux-${ORT_ARCH:?请先选择控制端}-1.23.2"
wget "https://github.com/microsoft/onnxruntime/releases/download/v1.23.2/$ORT_PACKAGE.tgz"
tar -xzf "$ORT_PACKAGE.tgz"
export ORT_ROOT="$HOME/src/$ORT_PACKAGE"
ls "$ORT_ROOT/include/onnxruntime_cxx_api.h"
file -L "$ORT_ROOT/lib/libonnxruntime.so"
ldd "$ORT_ROOT/lib/libonnxruntime.so"
```

确认库的架构与本机一致。若出现 `GLIBC` 或 `GLIBCXX` 版本缺失，先换用与目标系统兼容的 ARM64 或 x64 开发包，并更新 `ORT_ROOT`。在目标机原生编译。

```bash
cd "$PROJECT"
env PATH=/usr/bin:/bin bash real.sh build
ldd deploy/robots/go2/build/go2_ctrl
```

确认构建成功、没有 `not found` 或版本错误，且 `libddsc.so.0` 和 `libddscxx.so.0` 都来自 `/usr/local/lib/`。此前笔记本混用 ROS 2 和 SDK2 的 DDS 库曾在离线测试中触发内存错误。保留 `deploy/robots/go2/build/go2_ctrl` 的原始位置。

修改主控 C++ 后，重新设置对应平台的 `ORT_ROOT` 并运行上述构建命令。修改 `tools/` 下的工具后执行 `bash real.sh build-readonly`。

## 5. 台架验收与控制权交接

首次带动力测试前，按[项目说明](README.md)在隔离仿真和受保护台架核对关节顺序、轴向、PD、历史观测、输出限幅、站立过渡和遥控器。验证独立急停、断联及进程崩溃保护，安排保护员并做好防跌落支撑。提前确认当前固件恢复原厂控制的操作。尚未完成验收时停在只读查询阶段。[宇树支持中心](https://support.unitree.com/)

### 日常启动

已部署的机器每次新开终端先选择下面一组命令。首次部署如果仍在第 3 节的终端，可直接查询模式。

**笔记本**

```bash
cd ~/GO2_sim2real/MOE-CTS-real
export IFACE=enxec1ac35fa9ff
bash real.sh observe "$IFACE"
```

**Orin NX**

```bash
cd ~/go2-real
ip -br -4 addr
read -rp '第 3 节确认的 NX 内部控制网卡名：' IFACE
export IFACE
bash real.sh observe "$IFACE"
```

### 查询模式

```bash
bash real.sh check-mode "$IFACE"
```

| 查询结果 | 下一步 |
|---|---|
| `CheckMode OK form="0" name="mcf"` | 本机曾观测到的原厂模式。确认准备接管后执行释放 |
| `CheckMode OK` 且 `name=""` | 跳过释放，检查低层命令发布者 |
| 其他非空模式 | 先确认模式用途和控制端归属 |
| 查询失败、超时或崩溃 | 控制权未知，暂停启动并排查通信 |

### 按需释放并复查

**释放时机器人可能失去站立支撑。** 确认已悬吊固定、人员净空、独立急停可用后再执行。

```bash
bash real.sh release-mode "$IFACE"
```

在提示处手动输入 `RELEASE-实际网卡名`，笔记本示例为 `RELEASE-enxec1ac35fa9ff`。工具会复核模式，调用一次 `ReleaseMode()`，等待 3 秒后复查。若已为空，工具直接返回。实际调用后检查 `ReleaseMode code=0`，再独立查询一次。

```bash
bash real.sh check-mode "$IFACE"
```

确认 `CheckMode OK` 且 `name=""`。若返回码非零、仍有模式或程序崩溃，保持支撑并查明原因后再继续。

### 检查 rt/lowcmd

确认笔记本、NX 和其他控制端均已停止低层命令发布。在装有 ROS 2 Humble 和 Cyclone DDS RMW 的笔记本上，可另开终端执行以下交叉检查。即使主控运行在 NX，也可以从同一控制网络的笔记本检查，无需给 NX 安装 ROS 2。

```bash
source /opt/ros/humble/setup.bash
export ROS_DOMAIN_ID=0
export ROS_LOCALHOST_ONLY=0
export RMW_IMPLEMENTATION=rmw_cyclonedds_cpp
export CYCLONEDDS_URI='<CycloneDDS><Domain><General><Interfaces><NetworkInterface name="enxec1ac35fa9ff"/></Interfaces></General></Domain></CycloneDDS>'
ros2 topic info /lowstate --verbose --no-daemon --spin-time 5
ros2 topic info /lowcmd --verbose --no-daemon --spin-time 5
```

先确认能发现 `/lowstate` 发布者，再看 `/lowcmd` 的 `Publisher count`。仍有发布者时先查来源。若为 0 或话题消失，只能说明本次观察窗口未发现发布者。两者都不可见时先排查 DDS 网络。当前[主控入口](deploy/robots/go2/main.cpp)发现命令流量会直接退出，自动释放逻辑已移除。

## 6. 启动主控与选择策略

回到选定控制端的原终端，确认当前目录和网卡。**执行启动确认后主控会发送电机命令。**

```bash
pwd
echo "$IFACE"
env PATH=/usr/bin:/bin bash real.sh start "$IFACE"
```

手动输入 `REAL-实际网卡名`，笔记本示例为 `REAL-enxec1ac35fa9ff`。NX 使用自己的网卡名。保持支撑和摇杆回中，等程序连接、进入 Passive、完成两套策略初始化并稳定运行。仅看到 `Connected to robot.` 时仍需等候。如果崩溃，先支撑机器人并重新核对控制权。

| 操作 | 按住第一个键，再点按第二个键 |
|---|---|
| 从 Passive 进入固定站立 | `L2 + A`，过渡约 2 秒，等姿态稳定 |
| 站稳后或策略中回中停稳后蹲下并保持 | `L2 + A`，退出当前策略，约 2 秒进入低姿态 |
| 蹲稳后重新站起 | `L2 + A`，不自动恢复策略 |
| 运行 31K | 十字键 `↑ + Start` |
| 运行 75K | 十字键 `↓ + Start` |
| 在有外部支撑时返回 Passive | `L2 + B`，可能失去主动站立支撑 |

按住 L2 再点按 A，每次切换都要先松开 A。姿态过渡期间忽略再次切换和启动策略的请求。策略中要求 lx、ly、rx 的绝对值均小于 0.05，摇杆回中不代表机身已经停稳。Crouch 沿用 FixStand.qs[1] 和站立增益，持续输出位置指令。台架上需先核实该姿态、关节负载及支撑情况。L2+B 始终可请求阻尼，不能替代急停。

首次分别从稳定的 FixStand 测试两套策略。左摇杆控制前后和横移，右摇杆左右控制转向。摇杆回中时策略仍在执行。当前配置关闭固定速度指令，运动中切换策略尚未验证。

结束时摇杆回中，确认外部支撑后回到 Passive，按现场停机规程停止主控并恢复原厂控制权。独立急停用于紧急情况。`real.sh` 目前没有恢复原厂模式的命令，关闭终端或断开 SSH 也不会自动完成交接。
