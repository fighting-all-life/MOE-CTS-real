# Go2 EDU 实机操作手册｜Orin NX · MOE-CTS · 31K / 75K

更新于 2026-12-21。适用于本项目当前的 C++ 控制器、双策略和新增的 `L2+A` 蹲姿切换。命令都在 Bash 中执行。每段执行后先核对结果，再决定是否继续。

> **当前进度：软件已部署，尚未完成实机放行。** NX 编译、动态链接、双模型离线推理和模拟按键测试已通过。最近记录的 DDS 严格检查仍有相等的 tick，新增蹲姿未经带动力台架验证，当前固件的原厂控制恢复步骤也未核实。此时可执行第 1–3 节和附录中的离线检查。不要直接执行释放和启动命令。

| 场景 | 从哪里开始 |
|---|---|
| 使用已部署的板卡 | 第 1–3 节，登录、环境、只读检查 |
| 首次装机或更新源码 | 附录 A、B，完成后回到第 1 节 |
| 首次实机验证 | 第 4 节逐项验收，然后按第 5–7 节分阶段操作 |
| SSH 断开、模式不明、无法启动 | 第 8 节，先找回原会话和确认现场状态 |

## 1. 登录板卡，进入 tmux

| 设备 | 角色 | 地址和目录 |
|---|---|---|
| 笔记本 | SSH、上传、独立检查 DDS 发布者 | `enxec1ac35fa9ff`，`192.168.123.99`，`/home/zxm/GO2_sim2real/MOE-CTS-real` |
| Orin NX | 唯一计划运行主控的设备 | `eth10`，`192.168.123.18`，`/home/unitree/go2-real` |
| Go2 运动控制板 | 提供状态、接收控制命令 | IP 以现场设备资料为准，不能把 NX 地址当作运动控制板地址 |

**笔记本终端 A**，接好开发口网线后执行。

```bash
ip -br -4 addr
ip route get 192.168.123.18
ssh unitree@192.168.123.18
```

路由应走笔记本有线网口。若 NX 登录提示选择 Foxy 或 Noetic，直接回车跳过。以下命令在 **NX** 执行。

```bash
~/.local/bin/tmux -V
~/.local/bin/tmux ls
pgrep -ax go2_ctrl
```

首次使用时 tmux 可能提示没有服务器。若已有主控进程或其他人在操作，先核对控制权，禁止重复启动。进入名为 go2 的会话，存在时会直接接入。

```bash
~/.local/bin/tmux new-session -A -s go2
```

若接入后看到正在运行的程序或确认提示，先辨认现场状态，不要粘贴命令。仅在空闲的 Shell 提示符下继续。

## 2. NX 环境和文件检查

**NX 的 tmux 内**，每次新建 Shell 都要重新加载变量。

```bash
cd /home/unitree/go2-real
source /home/unitree/src/go2-env.sh
export IFACE=eth10
printf 'SDK_ROOT=%s\nORT_ROOT=%s\nIFACE=%s\n' "$SDK_ROOT" "$ORT_ROOT" "$IFACE"
date -Ins
timedatectl
ip -br -4 addr
ip route
env PATH=/usr/bin:/bin bash real.sh check
```

| 核对项目 | 本机部署值 |
|---|---|
| SDK_ROOT | `/home/unitree/unitree_sdk2`，提交 `b7fec60` |
| ORT_ROOT | `/home/unitree/src/onnxruntime-linux-aarch64-1.18.1`，CPU 推理，ARM64 单线程 |
| IFACE | `eth10`，实测 `192.168.123.18/24`，应为 UP |
| 模型 | 两份 policy.onnx 和两份 deploy.yaml 均通过 SHA256 校验 |
| 按键 | `up + Start -> 31K`，`down + Start -> 75K`，左右策略为空，固定速度关闭 |

如果当前日期又回到 1970 年，先看第 8 节。若设备或网卡变更，先依据现场资料用 `ip route get 运动控制板实际IP` 核实网口，不要照搬确认字符串。

检查三个二进制文件。缺失时转附录 B。

```bash
for bin in build/observe build/check_mode deploy/robots/go2/build/go2_ctrl; do
  file "$bin"
  ldd -r "$bin"
done
readelf -d deploy/robots/go2/build/go2_ctrl | grep -E 'RPATH|RUNPATH'
```

应均为 ARM aarch64，无 `not found` 或 `undefined symbol`。两项 DDS 库都应来自 `$SDK_ROOT/thirdparty/lib/aarch64`，主控的 ONNX Runtime 来自 `$ORT_ROOT/lib`。如果混入 ROS 或原厂 DDS，停止并核对构建配置。

## 3. 只读验证 DDS 和运动模式

**NX 的 tmux 内**，先读状态约 10 秒，保留原始输出和退出码。

```bash
mkdir -p "$HOME/go2-logs"
log="$HOME/go2-logs/observe-$(date +%Y%m%d-%H%M%S).log"
bash real.sh observe "$IFACE" 2>&1 | tee "$log"
observe_rc=${PIPESTATUS[0]}
printf 'observe exit=%s log=%s\n' "$observe_rc" "$log"
```

- 每秒有数据，实测约 500 帧，`q:` 后有 12 个关节角。严格通过需要退出码 0 且末行 `gaps=0 nonmonotonic=0 invalid=0`。
- `gaps` 只统计整秒无消息的窗口。还要看 `max_rx_gap_ms` 和 `max_imu_change_gap_ms`。策略周期为 20 ms，不能将其当成放行阈值。
- `nonmonotonic = equal_tick + backwards`。相同 tick 的两帧可能有不同的关节数据，不要直接去重。最近一次记录为 4,997 帧，3 次相等，0 次倒退，退出码 1。详见 [DDS 诊断记录](real.md)。
- 若退出码非零、数值异常或有明显中断，保留日志并排查。可以继续下面的模式查询，不要进入控制权交接。启动脚本不会自动核实本次 observe 的结果。

查询当前模式并记录原始结果，供停机后比对。

```bash
bash real.sh check-mode "$IFACE"
```

| 输出 | 处理 |
|---|---|
| `CheckMode OK form="0" name="mcf"` | 记录原模式，待确认固件和交接条件后再考虑释放 |
| `CheckMode OK` 且 `name=""` | 跳过释放，仍需排查其他低层发布者 |
| 其他非空名称 | 查清服务和控制端归属，不要盲目释放 |
| 超时、失败或程序退出异常 | 控制权未知，保持支撑并停止后续操作 |

## 4. 第一次带动力前的台架验收

使用本次编译的程序和实际模型。先在隔离仿真或无动力条件下核对以下项目。需要通电运动才能完成的检查，由现场人员在有保护的台架上分阶段进行，未完成前禁止下地或自由行走。

- [ ] 明确本机固件版本、原始模式、厂商规定的停机及恢复方式，现场人员已掌握独立急停。参阅[宇树支持中心](https://support.unitree.com/)。
- [ ] 有防跌落支撑和保护员，人员避开腿部运动范围，线缆固定。确认断联、状态停更、手柄丢失、程序崩溃时的保护行为。
- [ ] 核对两套模型的关节顺序、方向、零位和单位。当前 `joint_ids_map` 为 `[3,4,5,0,1,2,9,10,11,6,7,8]`，需与训练及实机对应。
- [ ] 对照 [31K](models/31K/params/deploy.yaml) 和 [75K](models/75K/params/deploy.yaml) 核对重力方向、10 帧历史、450 维输入、12 维动作、动作缩放、关节目标限幅及 PD。零输入输出有限不代表闭环正确。
- [ ] 检查 [状态机配置](deploy/robots/go2/config/config.yaml) 的站立与蹲姿目标。每腿蹲姿为 `[0, 1.36, -2.65]` rad，站姿为 `[0, 0.8, -1.5]` rad。蹲下后仍使用站立增益，需验证负载和温升。
- [ ] 确认只读通信检查通过、遥控器输入和组合键正常、其他控制端已退出。确认保护和恢复操作可执行，再开始受保护的控制权交接。

## 5. 控制权交接

> **释放模式可能导致机器人失去支撑。** 保持悬吊固定、人员净空、独立急停可用。按[宇树低层控制说明](https://github.com/unitreerobotics/unitree_sdk2_python#readme)避免高层与低层指令冲突。不要把本节和启动命令整段粘贴执行。

### 5.1 NX 复查并按需释放

```bash
bash real.sh check-mode "$IFACE"
```

如果模式已经为空，直接进入 5.2。只有已核实为可交接的原厂模式，且第 4 节前置条件满足时，才执行下一条。

```bash
bash real.sh release-mode "$IFACE"
```

在程序提示处手动输入 `RELEASE-eth10`。工具会再次核对模式，实际释放后等待 3 秒复查。若已调用释放，须看到 `ReleaseMode code=0`。再独立查询一次。

```bash
bash real.sh check-mode "$IFACE"
```

仅当显示 `CheckMode OK` 且 `name=""` 才继续。失败时保持支撑，先查清当前控制权。

### 5.2 笔记本终端 B 检查其他控制端

保留终端 A，在**笔记本本地新开终端 B**。本机使用 ROS 2 Humble，不要在 NX 上照抄网口。

```bash
source /opt/ros/humble/setup.bash
export ROS_DOMAIN_ID=0
export ROS_LOCALHOST_ONLY=0
export RMW_IMPLEMENTATION=rmw_cyclonedds_cpp
export CYCLONEDDS_URI='<CycloneDDS><Domain><General><Interfaces><NetworkInterface name="enxec1ac35fa9ff"/></Interfaces></General></Domain></CycloneDDS>'
ros2 topic info /lowstate --verbose --no-daemon --spin-time 5
ros2 topic info /lowcmd --verbose --no-daemon --spin-time 5
```

先确认能发现 `/lowstate` 发布者。若 `/lowcmd` 仍有发布者，查明来源，停止交接。两个话题都不可见时排查网络。发布者为零或话题不存在仅描述本次观察窗口，还要逐一确认 NX、笔记本、其他机器及旧策略没有在发命令。

## 6. 启动主控和验证遥控器

**回到终端 A 的 NX tmux**。复核当前终端和进程。若有现存主控、模式变化、环境不符或支撑不可靠，停止操作。

```bash
pwd
echo "$IFACE"
pgrep -ax go2_ctrl
bash real.sh check-mode "$IFACE"
```

应位于 `/home/unitree/go2-real`，网口为 `eth10`，没有其他主控进程，模式为空。

> **下一条命令经人工确认后会向电机发送控制指令，包括 Passive 阶段。** 仅在前面各项检查通过、现场具备保护条件时操作。

```bash
env PATH=/usr/bin:/bin bash real.sh start "$IFACE"
```

在交互提示中手动输入 `REAL-eth10`。不使用管道自动确认。启动器会检查文件、网卡和交互终端，不会自动释放模式或完成台架验收。

等待连接成功、两套策略完成初始化并出现以下提示。仅出现 `Connected to robot.` 时继续等候。

```text
L2+A: stand / crouch and hold. Center sticks before exiting a policy.
L2+B: Passive damping. Up+Start: 31K. Down+Start: 75K.
```

### 6.1 新版按键速查

按住组合键中的第一个键，再点按第二个键。每次触发后松开第二个键。方向键指十字键。

| 当前状态 | 按键 | 预期行为 |
|---|---|---|
| Passive 阻尼 | L2 + A | 约 2 秒进入 FixStand 固定站立 |
| FixStand 站稳 | L2 + A | 约 2 秒蹲下，进入 Crouch 并保持 |
| Crouch 蹲稳 | L2 + A | 重新站起，不自动恢复策略 |
| FixStand 站稳 | ↑ + Start | 进入 31K |
| FixStand 站稳 | ↓ + Start | 进入 75K |
| 31K 或 75K | 回中并停稳后 L2 + A | 退出策略，蹲下并保持 |
| 任意状态 | L2 + B | 请求 Passive 阻尼，可能失去站立支撑 |

- 姿态过渡期间忽略新的站蹲切换和策略启动请求。过渡完成后重新按键。软件以轨迹计时判断结束，实际稳定性仍需观察。
- 策略中左摇杆控制前后和横移，右摇杆左右控制转向。切换蹲姿要求 `lx`、`ly`、`rx` 的绝对值均小于 0.05。摇杆回中时策略仍在运行，程序没有据此验证机身已静止。
- 左右策略槽为空，固定速度指令关闭。首次不要在运行中直接互切策略。Passive 不维持姿态，Crouch 仍然带动力，两者都不能替代独立急停。

### 6.2 受保护台架验证顺序

1. 保持外部支撑，验证 Passive → FixStand → Crouch → FixStand。每次只点按一次 A，观察关节方向、支撑、负载及是否有振荡。另行验证有支撑时的 L2+B。
2. 站稳后单独测试 ↑ + Start。检查 31K 的静止响应，摇杆回中并确认停稳，再用 L2+A 退出策略并蹲下。
3. 确认蹲姿稳定，再按 L2+A 站起。站稳后单独测试 ↓ + Start，按相同步骤验证 75K。
4. 出现异常动作、持续振荡、控制失效或通信异常时按现场紧急处置规程处理，不要依赖 SSH 或继续试按组合键。台架验证结果须另行记录。

## 7. 正常结束与恢复原厂控制

1. 摇杆回中，确认机器人停稳并有可靠外部支撑。已验证蹲姿时可按 L2+A 蹲下，等过渡完成。此时仍在发指令。
2. 确认支撑可承重后按 L2+B，核对状态进入 Passive。若遥控器无响应，按现场异常处置流程执行。
3. 按现场停机规程停止前台程序。若使用 Ctrl+C，需确认主控已退出。它不会恢复原厂控制。回到 NX Shell 后执行下列只读检查。

```bash
pgrep -ax go2_ctrl
bash real.sh check-mode "$IFACE"
```

4. 在终端 B 重做 5.2 的发布者检查。确认自定义低层控制已停止后，按**当前固件已核实的宇树操作规程**恢复原厂模式。保持支撑，再次执行下方命令，与第 3 节的原始模式及厂商界面交叉核对。

```bash
bash real.sh check-mode "$IFACE"
```

5. 如果仍为 `name=""`、状态未知或恢复失败，不要撤掉支撑。当前 [real.sh](real.sh) 没有恢复原厂控制的子命令。`release-mode` 只做释放，不能反向恢复。不要混用其他项目的恢复脚本。

## 8. tmux 重连与常见故障

### SSH 中断

[tmux 会话可在终端分离后继续运行](https://github.com/tmux/tmux/wiki/Getting-Started)。在 NX 上推理时，笔记本外接网线与 NX 内部控制通信承担不同任务。**拔线、关终端或分离 tmux 都不能作为停机手段。** 未验证断联保护前，不做带动力拔线试验。

先由现场人员保证支撑和安全。恢复网络后从笔记本重新登录。

```bash
ssh unitree@192.168.123.18
```

在 NX 查询进程和会话，再接回原会话。这里不新建会话。

```bash
pgrep -ax go2_ctrl
~/.local/bin/tmux ls
~/.local/bin/tmux attach-session -t go2
```

仅分离终端时，按 Ctrl+B，松开后按 D。若找不到会话，不要直接重启主控，先确认进程、运动模式和低层发布端。不能用 `kill-session` 代替停机。

### 排查表

| 现象 | 处理 |
|---|---|
| `tmux: command not found` | 本板卡使用 `~/.local/bin/tmux`，不是系统全局安装 |
| Python 缺少 yaml | 用 `env PATH=/usr/bin:/bin bash real.sh check`，核对 `python3-yaml` |
| 找不到 SDK 或 ONNX | 在当前 Shell 重新加载 `~/src/go2-env.sh`，核对路径，按附录 B 编译 |
| `Clock skew detected` | 比较笔记本和 NX 的 `date -Ins`、`timedatectl`。停止控制后校时，确认系统及 RTC，再重新编译。板卡曾回到 1970 年，断电保持能力未验证 |
| `observe` 无数据或失败 | 检查 eth10、IPv4、路由、机器人状态和第 3 节日志，区分时间戳相等与倒退 |
| `CheckMode` 失败 | 控制权未知，检查网络、固件与服务，禁止强行释放 |
| `other process is using the lowcmd channel` | 其他低层命令仍在发布，返回 5.2，禁止绕过检查 |
| 策略中 L2+A 无效 | 等待机身停稳，确认运动轴回中，松开 A 后再点按，检查终端状态和手柄输入 |
| 程序崩溃或连接丢失 | 保持外部支撑，按现场规程处理，重新确认进程、发布端和控制权，禁止直接重启 |

## 附录 A｜首次部署或迁移

**已部署的这台 NX 日常运行跳过本附录。** 以下适用于空目录或新板卡。先确认 Ubuntu 20.04、ARM64 和网络条件，不覆盖厂商 SDK、原有项目或正在运行的程序。

### A1. 笔记本准备项目和依赖

NX 之前无法解析 GitHub 域名，因此从联网笔记本下载后传输。只在目标路径为空时执行。SDK 固定到本次验证过的提交。

```bash
cd /home/zxm/GO2_sim2real/MOE-CTS-real
NX=unitree@192.168.123.18
stage=$(mktemp -d)
pkg=onnxruntime-linux-aarch64-1.18.1
git clone https://github.com/unitreerobotics/unitree_sdk2.git "$stage/unitree_sdk2"
git -C "$stage/unitree_sdk2" checkout --detach b7fec6020eb93d4c059a6edf19905e12a75a8d3d
curl -fL "https://github.com/microsoft/onnxruntime/releases/download/v1.18.1/$pkg.tgz" -o "$stage/$pkg.tgz"
echo "c1dcd8ab29e8d227d886b6ee415c08aea893956acf98f0758a42a84f27c02851  $stage/$pkg.tgz" | sha256sum -c -
```

每条命令都成功后再上传。先检查远端目录，任一已存在就停下核实。升级现有项目请看附录 B。

```bash
ssh "$NX" 'test ! -e ~/go2-real && test ! -e ~/unitree_sdk2 && test ! -e ~/src/onnxruntime-linux-aarch64-1.18.1 && test ! -e ~/src/go2-env.sh && mkdir -p ~/src && mkdir ~/go2-real' &&
rsync -a --exclude=build real.sh SHA256SUMS tools deploy models README.md GO2_REAL.md fullReal.md LICENSE "$NX:go2-real/" &&
rsync -a "$stage/unitree_sdk2" "$NX:./" &&
rsync -a "$stage/$pkg.tgz" "$NX:src/"
```

### A2. 新 NX 检查依赖

在 NX 执行。已有板卡之前只补装了 `libfmt-dev`，其余基础依赖已经存在。

```bash
uname -m
head -1 /etc/nv_tegra_release
dpkg-query -W build-essential cmake python3-yaml iproute2 file libboost-all-dev libyaml-cpp-dev libeigen3-dev libfmt-dev libspdlog-dev
git -C ~/unitree_sdk2 rev-parse HEAD
```

新板卡如缺包且能访问匹配系统版本的 Ubuntu 软件源，检查拟安装列表后按需安装。若离线，从对应源获取 ARM64 包及其缺失依赖并核对摘要，不混装其他 Ubuntu 版本的库。

```bash
sudo apt update
sudo apt install git rsync build-essential cmake python3-yaml iproute2 file libboost-all-dev libyaml-cpp-dev libeigen3-dev libfmt-dev libspdlog-dev tmux
```

如果新机使用系统安装的 tmux，将本文的 `~/.local/bin/tmux` 替换为 `tmux`。

### A3. 新 NX 解压并建立环境脚本

```bash
cd ~/src
pkg=onnxruntime-linux-aarch64-1.18.1
echo "c1dcd8ab29e8d227d886b6ee415c08aea893956acf98f0758a42a84f27c02851  $pkg.tgz" | sha256sum -c - &&
tar -xzf "$pkg.tgz" &&
test ! -e go2-env.sh && cat > go2-env.sh <<'ENV'
export SDK_ROOT="$HOME/unitree_sdk2"
export ORT_ROOT="$HOME/src/onnxruntime-linux-aarch64-1.18.1"
ENV
```

这里采用 SDK 仓库自带的 ARM64 静态库和配套 DDS，不向 `/usr/local` 安装。显式设置 ORT_ROOT 会覆盖脚本里的 GPU 1.16.0 默认路径。本板卡实测 CPU 1.23.2 和 1.20.1 出现断言，后续选用 CPU 1.18.1。不要直接照搬其他机器的 ONNX 版本。

## 附录 B｜源码更新、编译和验证

### B1. 更新现有项目，首次部署跳过

先按第 7 节确认已停机。笔记本执行预览，检查是否会覆盖 NX 上的独立修改。脚本不会删除远端额外文件。

```bash
cd /home/zxm/GO2_sim2real/MOE-CTS-real
NX=unitree@192.168.123.18
files=(real.sh SHA256SUMS tools deploy models README.md GO2_REAL.md fullReal.md LICENSE)
rsync -ain --exclude=build "${files[@]}" "$NX:go2-real/"
```

确认差异后备份旧版并同步。以下两步均在同一个笔记本 Shell 中执行。

```bash
ssh "$NX" 'cd ~/go2-real && ! pgrep -x go2_ctrl && tar -czf "$HOME/src/go2-real-$(date +%Y%m%d-%H%M%S).tgz" .' &&
rsync -ai --exclude=build "${files[@]}" "$NX:go2-real/"
```

### B2. NX 原生编译

在 NX 执行。项目内的 `build` 目录必须来自本机架构。不能直接复制笔记本生成的二进制。

```bash
cd ~/go2-real
source ~/src/go2-env.sh
test -f "$SDK_ROOT/lib/aarch64/libunitree_sdk2.a" &&
test -f "$ORT_ROOT/include/onnxruntime_cxx_api.h" &&
test -f "$ORT_ROOT/lib/libonnxruntime.so" &&
env PATH=/usr/bin:/bin bash real.sh check &&
bash real.sh build-readonly &&
env PATH=/usr/bin:/bin bash real.sh build
```

看到 `[100%] Built target go2_ctrl` 后回到第 2 节检查链接。编译不会启动控制器。`build-readonly` 也会生成支持释放模式的工具，只有 `check-mode` 用于只读查询模式。

### B3. 本台 NX 的额外离线验证

本机曾单独编译以下测试程序，它不随仓库上传。仅当它与待测版本对应时使用。输入为零向量，不发送 DDS 电机指令。

```bash
cd ~/go2-real
source ~/src/go2-env.sh
test -x ~/src/check_ort_project && ~/src/check_ort_project models/{31K,75K}/exported/policy.onnx
```

两套模型预期分别输出 `inputs=450 finite outputs=12`。缺少测试程序时该项未验证。原 NX 站蹲改造前的备份为 `~/src/go2-crouch.DBET2x/before.tgz`，只包含部分改动前文件和旧主控，不能当作完整项目备份。

## 附录 C｜每次试验记录

将以下内容追加到笔记本的 [real.md](real.md)，保留失败及中止结果，不记录密码。

```text
日期、操作人、保护员、固件版本、主控版本或摘要：
NX 网口、SDK / ORT 路径、模型校验：
observe 日志路径、退出码、相等与倒退次数、最长接收间隔：
原始模式、控制端排查、交接结果：
支撑、急停及异常保护确认：
站立、蹲下、保持、重新站立、阻尼：
31K / 75K 分项结果、异常及中止原因：
主控退出、低层发布端复查、原厂模式恢复结果：
```
