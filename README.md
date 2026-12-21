# Go2 EDU | 31K / 75K 实机准备包

## 遥控器按键速查

适用于当前双策略包。程序启动后先进入 Passive。按住组合中的第一个键，再点按第二个键。方向键指十字键，和摇杆分开使用。

| 按键组合 | 功能 | 生效条件 |
|---|---|---|
| L2 + A | 请求固定站立 FixStand | 从 Passive 进入，按预设关节角约 2 秒过渡到站姿 |
| L2 + A（站立或策略中） | 蹲下并保持 Crouch | 策略中先回中并等机身停稳，按下后退出策略 |
| L2 + A（蹲稳后） | 再次站立 | 不自动恢复策略 |
| 方向↑ + Start | 选择 31K | 上方向已绑定 |
| 方向↓ + Start | 选择 75K | 下方向已绑定 |
| 方向← + Start | 无策略 | 未配置 |
| 方向→ + Start | 无策略 | 未配置 |
| L2 + B | 请求阻尼 Passive | 各状态均监听，切换后可能失去支撑 |
| L2 + Y | 切换固定速度指令 | 当前配置已关闭，无效 |

按住 L2 再点按 A，每次切换都要先松开 A。姿态过渡期间忽略再次切换和启动策略的请求。策略中要求 lx、ly、rx 的绝对值均小于 0.05，摇杆回中不代表机身已经停稳。Crouch 沿用 FixStand.qs[1] 和站立增益，持续输出位置指令。台架上需先核实该姿态、关节负载及支撑情况。L2+B 始终可请求阻尼，不能替代急停。

**首次验证**须先完成台架与安全检查。分别从固定站立状态测试两个策略，等姿态稳定、摇杆回中后再选择策略。程序允许策略间直接切换，运动中切换尚未验证。

**阻尼与固定站立的区别**在于关节是否主动保持角度。Passive 用阻尼抵抗关节运动，不维持站姿，不能替代硬件急停。FixStand 通过关节位置控制保持预设站姿。在策略模式下，左摇杆控制前后和横移，右摇杆左右控制转向。摇杆回中仍由策略控制。

这是待台架验证的源码包，不是已获实机放行的固件。未连接 Go2。默认 31K；可选 75K。无需训练 .pt、Isaac Lab、MuJoCo 或服务器训练环境。

- models/{31K,75K}/exported/policy.onnx 和 params/deploy.yaml 必须成对保留。parity.json 来自历史离线评测，不是真机报告。
- deploy/robots/go2/config/config.yaml 控制状态机。按住方向↑再按 Start 选择 31K，按住方向↓再按 Start 选择 75K。左右方向和固定指令保持关闭。控制器启动时读取配置，更新后需在安全停机后重新启动。
- deploy/ 为原 C++ 控制器副本，调整了模型路径、历史零填充、控制冲突退出、显式网口确认和跨平台 ORT 路径。tools/observe.cpp 是独立只读程序，不调用控制程序。
- 本包不包含 SDK2、ONNX Runtime 开发库及 JetPack。不要把服务器 build 目录拷到目标机。选择一个控制端，另一台不得发布命令。

## 1. 传输

服务器 RSS2026 根目录下，将 USER、HOST 替换为执行端用户和地址。目标使用空目录。

```bash
rsync -av --exclude='build/' --exclude='*.tar.gz' real/ USER@HOST:~/go2-real/
```

也可以传 real/go2-real.tar.gz，在目标机新建 ~/go2-real 并将压缩包内容解压到里面。SSH 到 NX 后在 NX 运行属于机载方案。笔记本方案在 Ubuntu x86_64 本机运行，用网线直连 EDU 开发口。

## 2. 完整性及只读通信

目标端按 [宇树 SDK2](https://github.com/unitreerobotics/unitree_sdk2) 安装相应架构 SDK，默认前缀 /usr/local。若已经预装，先核对版本，不要覆盖厂商环境。以下使用有 PyYAML 的系统 Python。

```bash
cd ~/go2-real
sudo apt install build-essential cmake python3-yaml iproute2 libboost-all-dev libyaml-cpp-dev libeigen3-dev libfmt-dev libspdlog-dev
bash real.sh check
bash real.sh build-readonly
ip -br -4 addr
ip route
```

本服务器仅离线检查：在 RSS2026 下使用 `env PATH="$PWD/../go2-rl-lab-env/bin:$PATH" bash real/real.sh check`。仅编译只读工具可用 `env SDK_ROOT="$PWD/../go2-sim-deps/git-sdk" bash real/real.sh build-readonly`。

NX 选择内部控制网口，不改出厂路由；笔记本选择直连网口，按设备交付资料设置同网段唯一地址，不使用 Wi-Fi 或 VPN。核对控制板路由后只读订阅 10 秒：

```bash
read -rp '控制板 IP: ' BOARD
ip route get "$BOARD"
read -rp '对应有线网卡: ' IFACE
bash real.sh observe "$IFACE"
```

仅订阅 domain 0 的 rt/lowstate。检查每秒样本、tick 递增、12 路关节角、gaps、invalid、nonmonotonic。无数据首查接口与网络。即使返回 0 也不证明手柄、控制权、保护或传感器标定通过。

## 3. 编译主控（不会启动）

选与系统匹配的 [ONNX Runtime C/C++ 开发包](https://github.com/microsoft/onnxruntime/releases)。笔记本参考 x64 1.23.2；NX 必须选择与 JetPack、CUDA、系统 ABI 兼容的 aarch64 包。不要把 Python wheel 当 C++ 开发包。设 ORT_ROOT 指向解压后含 include/onnxruntime_cxx_api.h 与 lib/libonnxruntime.so 的目录。

```bash
read -rp 'ORT 开发包绝对路径: ' ORT_ROOT
export ORT_ROOT
bash real.sh build
ldd deploy/robots/go2/build/go2_ctrl
```

SDK2 主控按 /usr/local 安装布局查找。若有 not found、架构或版本冲突先停止。两端分别编译。不要移动 build/go2_ctrl，配置定位依赖目录名。

## 4. 带动力测试前必须完成

- 将目标版本 go2_ctrl 在隔离仿真和受保护台架验收，复核关节与轴向、重力、遥控器、10 帧历史、输出、PD、站立过渡、指令和目标限幅。之前双进程实测使用独立模拟控制器，不是本程序。当前 YAML 速度范围是训练值，关闭固定指令不等于限速。
- 核对[宇树具体固件规程](https://support.unitree.com/)，验证断联、停更、手柄丢失、超期、进程崩溃保护和独立急停。确认厂商控制权交接、单一发布端、防跌落支撑、人员净空、保护员与线缆管理。任一未确认就停在只读阶段。
- 通过上述验收后，唯一控制端的人工入口为 `bash real.sh start "$IFACE"`，需再次输入确认。它会发电机命令，不可当网络测试。确认提示不是安全联锁。
- 初始 Passive，L2+A 请求站立。首次测试从稳定站立状态分别验证两个策略。策略间的运动中切换尚未验证。L2+B 请求阻尼，可能失去支撑，不能替代急停。结束时按现场规程支撑、停机并恢复控制权，不能靠拔网线或关闭 SSH。

本次服务器只做了文件校验、两套 ONNX CPU 零输入冒烟测试和只读工具编译；未编译目标端主控、未测真实通信、未上机。
