# 14 雷达交互：有人亮屏、无人熄屏、有人说话

> 本文件记录「根据雷达做一个交互系统」这一需求的实现状态、已确认的硬件事实、
> 实机排查出的缺陷，以及仍待验证的部分。需求原文：
>
> 1. 我的设备有雷达，根据雷达做一个交互的系统；
> 2. 探测到有人就说一些有趣的话（笑话、天气、知识、游玩出行、假期）；
> 3. 有人就亮屏，没有人一定时间就黑屏。

## 0. 一句话现状

**雷达已确认并在真机上读通（AT581x，GPIO21）；有人亮屏、问候语音与字幕、
复位压测均已在真机上通过。仍待人工验证：60 s 无人熄屏的真实观感和语音音质。**

| 需求 | 状态 | 验证级别 |
| --- | --- | --- |
| 雷达读「有人/无人」 | ✅ 读通 | **真机**：`/presence` 的 `level`、`rising_edges` 随动作变化 |
| 有人亮屏 | ✅ 已实现 | 逻辑已编译；亮屏动作本身需熄屏后才能观察 |
| 无人超时黑屏 | ✅ 已实现 | **未在真机观察到**（测试时一直有人走动，从未连续 60 s 无动作） |
| 有人说有趣的话 | ✅ 已实现 | **真机**：强制问候 25 次 + 复位压测 6 轮无崩溃；**音质未听过** |

## 1. 雷达：AT581x，存在信号在 GPIO21

### 当时为什么判断错了

上一版文档写的是「`0x28` 查不到任何公开资料，协议未确认」，并据此把驱动做成
`Read()` 恒返回 false。**这个结论是错的，原因是当时只搜了「寄存器布局」，
没有搜「这块底座的雷达是什么」。** 实际上资料很公开：

| 事实 | 来源（三处独立来源互相印证） |
| --- | --- |
| 雷达芯片是 **AirTouch AT581x** 5.8 GHz 微波雷达，模块 MoreSense `MS58-3909S68U4` | espp `at581x` 驱动文档；ESPHome `at581x` 组件文档 |
| I2C 地址 `0x28`，SDA=GPIO41、SCL=GPIO40（底座总线） | ESPHome 已合并的 PR #6297；espp 示例 |
| **存在信号走独立输出脚 GPIO21，高电平有效**；I2C 只负责配置灵敏度/保持时间等 | espp：“configured over I2C, detection reported on a dedicated active-high output GPIO”；esp-bsp：`BSP_PMOD1_IO5 = GPIO_NUM_21` |
| 只用这一个 GPIO 脚就能工作，不需要 I2C 初始化 | ESPHome 文档：“possible to use this sensor with only a single GPIO pin” |

> 关键纠正：**「有人/无人」不是从 I2C 寄存器读出来的。** 上一版设计了
> `Read()` 去读 I2C，这条路在这颗芯片上本来就不存在。

### 现在的驱动做什么

`main/standby/dock_radar.*`：

1. **用 `0x28` 的 I2C 应答确认底座在位**（只探测，不写寄存器）。没有底座时 GPIO21
   悬空，读到什么都不可信，绝不能把悬空脚当成「雷达说没人」去黑屏。
2. 把 GPIO21 配成**输入 + 下拉**（芯片掉电/未驱动时读到「无动作」而不是噪声）。
3. `Read()` 返回 GPIO21 电平。**上电后 5 s 预热期内返回 false**（芯片有自检阶段），
   上层对「读失败」的约定是保留上一次判定，所以预热期不会误黑屏。
4. **不写任何 I2C 寄存器**，使用芯片出厂默认配置。灵敏度/保持时间要不要调，
   等观察默认行为之后再决定（见 §8）。

没有可靠的失败回退之前，亮灭屏都不由「猜出来的东西」驱动，这条原则保留。

### `/radar` 与 `/presence` 的雷达字段

```json
{"chip":"AT581x","address":"0x28","detected":true,"presence_source":"gpio21",
 "presence_readable":true,"warming_up":false,"level":0,
 "rising_edges":6,"falling_edges":6,"probe_failures":0}
```

`rising_edges` 是**轮询（200 ms）看到的**上升沿数，不是中断计数；
短于 200 ms 的脉冲会漏掉，对本用途足够。

## 2. 架构：为什么分成这几层

```text
PresenceSensor (抽象接口)      presence_sensor.h
   └─ DockRadarSensor          dock_radar.*      ← 引脚/芯片细节只在这里
PresenceService                presence_service.* ← 判定策略、去抖、亮灭屏、问候
   ├─ PresenceLine[]           presence_content.* ← 文案
   └─ 预生成语音片段            assets/presence/*.ogg
```

- **协议与策略分离**：换雷达只改驱动，`PresenceService` 不动。这次从「I2C 读」
  改成「GPIO 读」，上层只改了「到来」判定，没有碰亮灭屏逻辑，印证了这层分离。
- **策略与硬件分离**：`PresenceService` 只碰 `Board::GetBacklight()` 和
  `Application::PlaySound()`，不直接碰 I2C/GPIO。
- **没有雷达时优雅降级**：`Board::GetPresenceSensor()` 返回 `nullptr` 或
  `IsAvailable()` 为 false 时，行为与改动前一致（不熄屏、不问候）。

## 3. 策略里的关键约束

这些都来自已有代码或踩过的坑，不是拍脑袋。

1. **非 idle 不熄屏。** 正在对话时黑屏会把字幕直接掐掉。只有 `kDeviceStateIdle`
   才允许熄屏；一旦状态离开 idle 且屏幕是黑的，立刻亮回来。
2. **读失败 ≠ 人走了。** 读失败既不累加也不清零去抖计数，保留上次判定。
3. **无人判定比有人判定更保守。** `kAbsentDebounce=3` 而 `kPresentDebounce=1`：
   误判成「无人」会直接黑屏，误判成「有人」只是多亮一会儿。
4. **「到来」才问候，「看到人」就亮屏。** AT581x 是**动作型**雷达，人静坐时输出
   会时断时续，`present` 会来回翻转。如果每次翻转都问候，只靠 180 s 冷却兜底会
   很吵。所以问候要求「离开超过 30 s（`kArrivalGapUs`）再出现」，亮屏不受此限。
5. **从第一次有效读数开始计时。** 开机时前面本来就没人，`last_seen_us_` 一直是 0，
   屏幕会永远不熄。现在用「第一次有效读数的时刻」作为无人计时起点；
   雷达一直读不到时（起点也是 0）仍然不熄屏，降级行为不变。

### 熄屏与亮度

- 熄屏 = 背光降到 0（真黑屏），不是调暗。
- **必须在压暗之前读当前亮度**并保存；有人时原样恢复。
- 熄屏用 `SetBrightness(0, /*permanent=*/false)`：重启后不会一直是黑的。

### 问候

- 五类轮流：每次换到下一个分类，分类内随机挑一条，且不连续重复同一条。
- 冷却 180 s。
- **字幕走 `ShowNotification` 而不是 `SetChatMessage`**：assistant 气泡只在
  listening/thinking/speaking 场景显示，而问候发生在 idle 场景。
- 字幕时长 8 s（`ShowNotification` 钳到 1–8 s）；片段较长时字幕会比语音早消失，
  这是取舍：宁可字幕早退，也不要一条横幅长期盖住 UI。

### 界面上的雷达标识

- **状态栏小人图标**：雷达判定「有人」时，时钟左侧显示 Material Symbols 的
  `PERSON` 字形（薄荷色），无人时隐藏。由 `PresenceService::ApplyPresence()` 在主任务里
  调用 `Display::SetPresenceDetected()` 驱动；熄屏期间也同步，亮屏瞬间图标即正确。
  图标跟随的是去抖后的判定，所以动作型雷达在静坐时会随信号掉落而闪烁，这是雷达特性。
- **问候字幕底部的雷达图标**：雷达触发的问候走 `Display::ShowRadarNotification()`，
  横幅底部多留一行内边距并画一个同心圆雷达徽标；普通 `ShowNotification()` 会清掉徽标与
  多余内边距。字库里没有雷达字形，所以用三个 LVGL 圆（外环、内环、圆心）绘制，不新增字体。
  徽标是横幅的子对象，横幅超时或被 `SetStatus()` 隐藏时自动跟着隐藏。
- `/state` 新增 `presence_icon`、`radar_badge` 两个布尔字段，供实机断言。
- 其他界面（非 rich UI）不重写这两个虚函数时：图标被忽略，雷达通知退化为普通通知。

## 4. 语音为什么是预生成的，以及片段**必须**是什么格式

需求里「说一些有趣的话」需要出**人声**。

| 方案 | 结论 |
| --- | --- |
| 运行时 esp-tts 合成 | ❌ **放不下**。中文音色库 `voice_set_xiaole` 实测 3.49 MB，而 app 分区只剩 1.23 MB |
| 走服务器让 AI 现场生成 | ❌ **协议不支持**。设备→服务器只有 `hello`/`listen`/`abort`/`mcp`，没有「请念这段文本」的消息 |
| **离线合成后烧进固件** | ✅ 采用。SAPI + PyAV 预生成 20 条，约 262 KB |

> 用户偏好「优先走服务器 AI」。设备端没有任何可以让服务器开口的通道，当前无法实现。
> 若之后要做，需要服务端新增一条消息类型，设备端再加一条处理分支。

### 片段格式（这是实机崩溃换来的结论，别再改回去）

**必须是：24 kHz、单声道、60 ms 帧、纯 SILK 宽带。** 即与设备解码器默认配置
（`AudioService::Initialize` 按 `codec->output_sample_rate()` / `OPUS_FRAME_DURATION_MS`
打开）完全一致，播放时**不重开解码器、不重采样**。

早先版本按「现有音效都是 48 kHz」生成了 48 kHz / 20 ms / 混有 HYBRID 与 CELT 的片段，
**这个前提是错的**：用 `scripts/ogg-info.py` 实测，`main/assets/common/*.ogg` 全是
**16 kHz、SILK 宽带、60 ms**。48 kHz 片段让 `SetDecodeSampleRate()` 重开解码器并
创建 48k→24k 重采样器，这条路径从未在设备上跑过，强制问候第 1 次就崩溃。

`scripts/gen-presence-clips.py` 现在固定：`libopus`、`application=voip`、
`frame_duration=60`、`cutoff=8000`（限制到宽带，否则 24 kbps 会混入 HYBRID）。
验证命令：

```powershell
python scripts/ogg-info.py main/assets/presence/*.ogg
# 期望每个文件：input_rate=24000 modes={('SILK', 'WB', 60, 0): N}
```

### 文案与语音同源

脚本**解析 `presence_content.cc` 提取文案**（不是另存一份），同时生成
`main/standby/presence_clips.h`。改文案后必须重跑脚本，否则链接期因符号缺失而失败
（有意的：宁可编不过，也不要屏幕显示新文案、喇叭念旧文案）。

```powershell
# 需要 Windows SAPI 和 PyAV。国内 PyPI 直连可能被重置，用镜像：
python -m venv tmp/venv-av
tmp/venv-av/Scripts/python.exe -m pip install av -i https://pypi.tuna.tsinghua.edu.cn/simple
tmp/venv-av/Scripts/python.exe scripts/gen-presence-clips.py
tmp/venv-av/Scripts/python.exe scripts/gen-presence-clips.py --header-only
```

## 5. 调试端点

| 端点 | 用途 |
| --- | --- |
| `GET /presence` | 当前判定与统计：`present`、`screen_off`、`read_ok/fail`、`greetings`、亮灭屏次数、雷达字段、各关键任务的栈余量 `stack_free` |
| `GET /presence?greet=1` | **强制一次问候**，不受冷却限制。用来单独验证「亮屏+出声+出字幕」 |
| `GET /radar?reg=0&count=16` | 读 I2C 原始寄存器（仅诊断，存在检测不依赖它；AT581x 不一定支持这种读法，`ok:false` 属正常） |

`stack_free` 是各任务栈余量的**历史最小值**（字节），键：`lvgl`、`main`、`opus`、
`presence`、`weather`。它是这次定位崩溃的关键工具，见 §6。

## 6. 实机排查：偶发崩溃的根因是 LVGL 任务栈只剩 68 字节

> 这一节记录的是**排查过程与失败路径**，下一个遇到「调度器里崩溃」的人应该先读它。

### 症状

接通雷达后，真机复位压测出现偶发崩溃，且**每次崩溃现场寄存器几乎一样**：

```text
Guru Meditation Error: Core 1 panic'ed (LoadStoreError / LoadProhibited / StoreProhibited)
PC : 0x4038622e  (vPortYieldFromInt, portasm.S:657)
A2 : 0x4037cca0  EXCVADDR : 0x4037cca0   ← 落在 spi_device_polling_end 里
A8 : 0x8037dac0                           ← esp_crosscore_isr 的返回地址
Backtrace: ... |<-CORRUPTED
```

崩溃比例：修复前复位压测 1/6、启动轮询 1/4～3/4；旧日志里 100 来份干净抓取中也有
1 份（`card-fix2-serial.txt`，同样紧跟在「Weather updated」之后）。

### 走错的路（别再重复）

1. **以为是雷达事件处理的问题。** 崩溃常紧跟「Presence detected」。但有一次
   `presence_events=0` 也崩了，直接推翻。presence 任务栈实测余量也有 2.9 KB。
2. **以为是 48 kHz 问候片段。** 强制问候第 1 次就崩，确实是一个原因（见 §4），
   换成 24 kHz 后强制问候 20/25 次通过；但**开机自然触发时仍然崩**，说明
   还有第二个独立的原因。不要因为「改了一处就不崩了」就停手，要用复位压测量比例。
3. **读 FreeRTOS 源码猜。** `vTaskSwitchContext` 的 3706 行其实是栈溢出金丝雀检查，
   但真正的崩溃点在更早的 `vPortYieldFromInt`，读源码不如直接量。

### 怎么定位的

1. **看寄存器**：崩在 `vPortYieldFromInt`，它先读 `pxCurrentTCBs[core]`，再通过 TCB
   里的指针写协处理器保存区。`A2` 却是 `spi_device_polling_end` 里的**代码地址**——
   说明「当前任务的 TCB 被写坏了」，被写进去的是某个栈帧里的返回地址。
2. **推断**：正在做 SPI 屏幕传输的任务（LVGL 渲染任务）栈溢出，踩坏了相邻的 TCB。
   金丝雀检查在后面的 `vTaskSwitchContext` 才跑，所以**不会打印友好的
   `stack overflow in task` 提示**，只会在远离原因的地方以各种不同的异常类型崩溃。
3. **量**：用 `xTaskGetHandle` + `uxTaskGetStackHighWaterMark` 把栈余量放进
   `/presence`，启动后轮询：

   ```text
   taskLVGL  7168 字节栈，余量 68 字节   ← 紧贴溢出边缘
   main      余量 5948    opus 16692    presence 2924    weather 3500~5300
   ```

### 修复与验证

- `lcd_display.cc`：Rich UI 下把 LVGL 任务栈设为 `CONFIG_RICH_UI_LVGL_TASK_STACK`
  （默认 12288）。其他板子不受影响。
- 修复后 LVGL 栈余量 **5184 字节**，强制问候 10 次之后仍是 5184（没有被问候路径吃掉）。
- **强制问候 25 次 + 复位压测 6 轮：0 次崩溃**（修复前 1/6）。
- 仍应在长稳测试里观察：栈余量是历史最小值，长时间运行遇到更重的画面（雨雪特效、
  快捷面板）后需要再读一次 `/presence`。

### 可复用的结论

- **「崩在调度器里、寄存器反复一样、异常类型却各不相同」先怀疑栈溢出踩坏了 TCB**，
  别去读调度器。
- **默认栈大小不是安全值。** 给任何新增的重负载加之前，先量 high-water mark。
- 改了 Kconfig 之后才暴露的构建错误，先看 PATH 长度（见 §7）。

## 7. 构建环境坑：PATH 超过 8191 字符

在同一个 PowerShell 会话里反复 `export.ps1`，PATH 会不断变长。超过 cmd.exe 的
8191 字符上限后，ninja 通过 cmd.exe 调用的 `python` 会找不到：

```text
'python' is not recognized as an internal or external command
FAILED: generated_assets.bin
```

它**只在重新生成资源时才暴露**（改 Kconfig/sdkconfig 之后），增量编译不触发，容易
误判成代码问题。烧录脚本会因此烧进**旧固件**——本轮就有一次，靠 `lvgl=68`（旧值）
才发现。用 `scripts/idf-build.ps1`（全新进程 + PATH 去重）编译。

## 8. 待办与未验证

**需要人工配合（真机）**

- **60 s 无人熄屏**：测试时一直有人走动，从未连续 60 s 无动作。请离开设备 70 s，
  看 `/presence` 的 `screen_off` 是否变 true、背光是否真的黑；回来后是否恢复原亮度。
- **语音音质与音量**：只验证了格式和不崩溃，没人听过。
- **字幕 8 s 与最长语音的错位观感**。
- **底座拔掉后的降级行为**。

**已知风险（设计层面，不是缺陷）**

- AT581x 是**动作型**雷达：人**静坐不动**时输出会掉，60 s 后屏幕会熄。
  这是需求「无人一定时间就黑屏」在动作雷达上的固有限制。若体验不佳，
  可通过 I2C 调大 `trigger_keep`（espp/ESPHome 的 `at581x` 驱动有完整寄存器表）
  或灵敏度。**这时才需要写寄存器**，应先在实机观察默认行为再改，并保持改动可开关。
- 5.8 GHz 会穿墙，默认灵敏度下隔壁房间走动可能触发。需要实测后决定是否降灵敏度。

**已知未处理**

- 新增 C/C++ 文件未跑 clang-format（本机未找到可执行文件）。

**已处理（留档，避免重复排查）**

- **`PlaySound` 卡主任务 3～9 s（已修）。** 最初在主任务里调用 `Application::PlaySound`，
  而 `AudioService::PlaySound` 往解码队列推包是 `wait=true`、队列只有 20 个包
  （60 ms 一帧约 1.2 s）。**实测**（给调用前后打点）：8 次问候分别阻塞
  3254 / 4150 / 4340 / 4455 / 5602 / 5829 / 5834 / 8773 ms，几乎等于整段语音时长。
  主任务是应用事件循环，卡住期间状态机、按键、UI 调度、协议消息都不处理。
  现改为 `PlayClipAsync()` 在一次性后台任务 `presence_play`（4 KB 栈，实测余量约
  2.7 KB）里播放；一次只放一条，上一条未结束就跳过且不消耗冷却。
  修复后主任务不再被占用，8 次问候无崩溃。
- **`scripts/tests` 的 12 个 error 与本改动无关。** 它们是 Windows 环境问题：
  `WinError 32/5`（临时目录被占用/拒绝访问，`test_build`）、`WinError 2`
  （找不到外部程序，`test_ci_selection`）。没有任何一条涉及 presence 或音频文件。
  Windows 上这批测试本来就不可靠，应在 Linux/CI 上作为基线。

## 9. Kconfig

| 项 | 默认 | 含义 |
| --- | --- | --- |
| `RICH_UI_PRESENCE_ENABLE` | y | 总开关。关掉后不编译任何 presence 代码 |
| `RICH_UI_PRESENCE_SCREEN_OFF_SEC` | 60 | 无人多久熄屏 |
| `RICH_UI_PRESENCE_GREET_COOLDOWN_SEC` | 180 | 两次问候的最短间隔 |
| `RICH_UI_LVGL_TASK_STACK` | 12288 | LVGL 任务栈字节数（默认 7168 实测只剩 68 字节） |

## 10. 工具脚本

| 脚本 | 用途 |
| --- | --- |
| `scripts/idf-build.ps1` | 全新进程 + PATH 去重后运行 `idf.py`，规避 §7 的坑 |
| `scripts/reboot-soak.ps1` | 反复复位设备抓串口，统计崩溃比例（本轮量化修复效果的依据） |
| `scripts/ogg-info.py` | 打印 ogg/opus 的采样率、帧长、编码模式，核对音频规格 |
| `scripts/gen-presence-clips.py` | 生成问候语音与 `presence_clips.h` |
| `tmp/greet-stress.ps1`、`tmp/stack-poll.ps1` | 与本设备 IP 和 `/presence` 字段绑定的一次性取证脚本，留在 `tmp/` |
