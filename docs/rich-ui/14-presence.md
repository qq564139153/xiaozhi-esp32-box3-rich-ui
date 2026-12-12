# 14 雷达交互：有人亮屏、无人熄屏、有人说话

> 本文件记录「根据雷达做一个交互系统」这一需求的实现状态、**未完成的阻塞点**，
> 以及接手者应当怎么继续。需求原文：
>
> 1. 我的设备有雷达，根据雷达做一个交互的系统；
> 2. 探测到有人就说一些有趣的话（笑话、天气、知识、游玩出行、假期）；
> 3. 有人就亮屏，没有人一定时间就黑屏。

## 0. 一句话现状

**交互骨架已完成并编过；雷达协议未确认，所以当前实机上不会真的因雷达而亮/熄屏，也
不会出声。** 缺的不是代码，是「底座上 0x28 到底是哪颗芯片」这一个事实。

| 需求 | 状态 | 说明 |
| --- | --- | --- |
| 有人亮屏 | ✅ 已实现 | 判定有人 → 恢复熄屏前保存的亮度 |
| 无人超时黑屏 | ✅ 已实现 | 默认 60 s，背光降到 0；对话中不黑屏 |
| 有人说有趣的话 | ✅ 已实现 | 5 类 20 条，离线预生成语音，屏幕同步出字幕 |
| 雷达读「有人/无人」 | ❌ **阻塞** | 驱动只会探测地址，`Read()` 恒返回 false |

未做实机验证（编译通过 ≠ 实机通过，见 `AGENTS.md`）。

## 1. 阻塞点：0x28 是什么芯片

### 已实测确认的事实

启动日志里底座 I2C 总线（GPIO40/41）上有两个设备：

```text
I EspBox3Board: I2C scan (dock bus): 2 device(s) at 0x28,0x38
```

| 地址 | 结论 | 依据 |
| --- | --- | --- |
| `0x38` | AHT30 温湿度 | 官方 BSP `bsp_sensor_init()` 明确绑定 |
| `0x28` | **未识别** | 官方 BSP 完全没提到这个地址 |

底座正面确实有 "Radar" 丝印开孔，铭牌为 `ESP32-S3-BOX-3-SENSOR-01-V1.1`。
已查过的资料里**没有任何一份说明 0x28 的寄存器布局**（官方 BSP 源码、
esp-bsp 仓库、公开搜索均无）。

### 为什么没有「先猜一个跑起来」

猜寄存器有两个真实风险，都会让问题更难定位：

1. 对未知芯片乱写初始化序列，可能让它进入异常状态，或干扰同总线上的 AHT30；
2. 一旦亮屏/熄屏由一个猜出来的寄存器驱动，屏幕会随机黑屏，而现场很难分清是
   「协议猜错了」还是「策略写错了」。

所以 `DockRadarSensor` 只做三件事：**探测地址、不写任何寄存器、`Read()` 返回
false**。上层收到 false 会保留上一次判定——**绝不会把人误判成离开而黑屏**。

### 接手后怎么确认（推荐顺序）

1. **看丝印**：拆下底座，拍雷达窗口/模块上的型号丝印。这是最快也最可靠的一步。
2. **读寄存器**：固件已提供 `/radar` 端点，直接读原始字节。让人站到设备前/离开，
   反复读同一段寄存器，看哪些字节会变：

   ```powershell
   # 默认读 0x00 起 16 个字节
   Invoke-RestMethod "http://<ip>:8080/radar"
   # 指定起始寄存器与个数（十进制）
   Invoke-RestMethod "http://<ip>:8080/radar?reg=0&count=32"
   ```

   返回 `{"reg":0,"count":16,"ok":true,"data":"A1B2..."}`。`ok:false` 说明该芯片
   不支持这种「先写寄存器地址再读」的读法，或者不在总线上。
3. **拿到数据手册后**：只需要实现 `DockRadarSensor::Read()`（以及必要时在
   `Initialize()` 里补初始化序列）。**上层一行都不用改**——这正是
   `PresenceSensor` 抽象存在的理由。

> 注意：若确认它其实是 UART 型雷达（LD2410/LD2450 一类常见模块走 UART 而非 I2C），
> 那么 0x28 可能是别的器件（如红外/光感），需要重新核对底座原理图。

## 2. 架构：为什么分成这几层

```text
PresenceSensor (抽象接口)      presence_sensor.h
   └─ DockRadarSensor          dock_radar.*      ← 协议细节只在这里
PresenceService                presence_service.* ← 判定策略、去抖、亮灭屏、问候
   ├─ PresenceLine[]           presence_content.* ← 文案
   └─ 预生成语音片段            assets/presence/*.ogg
```

- **协议与策略分离**：确认型号只改驱动，`PresenceService` 不动。
- **策略与硬件分离**：`PresenceService` 只碰 `Board::GetBacklight()` 和
  `Application::PlaySound()`，不直接碰 I2C。
- **没有雷达时优雅降级**：`Board::GetPresenceSensor()` 返回 `nullptr` 时，
  `PresenceService` 不创建轮询任务，行为与改动前一致。

## 3. 策略里的三条关键约束

这三条都来自已有代码或踩过的坑，不是拍脑袋。

1. **非 idle 不熄屏。** 正在对话时黑屏会把字幕直接掐掉。只有 `kDeviceStateIdle`
   才允许熄屏；一旦状态离开 idle 且屏幕是黑的，立刻亮回来。
2. **读失败 ≠ 人走了。** 一次 I2C 失败后既不累加也不清零去抖计数，保留上次判定。
   否则总线抖动会让屏幕反复闪。
3. **无人判定比有人判定更保守。** `kAbsentDebounce=3` 而 `kPresentDebounce=1`：
   误判成「无人」会直接黑屏，误判成「有人」只是多亮一会儿。

### 熄屏与亮度

- 熄屏 = 背光降到 0（真黑屏），不是调暗。
- **必须在压暗之前读当前亮度**并保存；有人时原样恢复。
  （`P9 夜灯关闭后亮度回不到原值` 踩的就是「读晚了读到已压暗的值」。）
- 熄屏用 `SetBrightness(0, /*permanent=*/false)`：重启后不会一直是黑的。

### 问候

- 五类轮流：每次换到下一个分类，分类内随机挑一条，且不连续重复同一条。
- 冷却 180 s，防止人在雷达边缘反复进出时念个不停。
- **字幕走 `ShowNotification` 而不是 `SetChatMessage`。** assistant 气泡只在
  listening/thinking/speaking 场景显示，而问候发生在 idle（待机）场景，
  用 `SetChatMessage` 屏幕上一个字都不会出现。
- 字幕时长给 8 s：`ShowNotification` 会钳到 1–8 s，而最长的语音片段有 10.2 s，
  所以字幕会比语音早消失。这是取舍——宁可字幕早退，也不要一条横幅长期盖住 UI。

## 4. 语音为什么是预生成的（重要，别再走回头路）

需求里「说一些有趣的话」需要出**人声**。两条路线都评估过：

| 方案 | 结论 |
| --- | --- |
| 运行时 esp-tts 合成 | ❌ **放不下**。中文音色库 `voice_set_xiaole` 实测 3.49 MB，而 app 分区只剩 1.23 MB |
| 走服务器让 AI 现场生成 | ❌ **协议不支持**。设备→服务器只有 `hello`/`listen`/`abort`/`mcp`，没有任何「请念这段文本」的消息 |
| **离线合成后烧进固件** | ✅ 采用。SAPI + PyAV 预生成 20 条，共 297 KB |

> 用户最初偏好「优先走服务器 AI，网络不好再本地」。经查协议，**设备端没有任何
> 可以让服务器开口的通道**，这个偏好当前无法实现。若之后要做，需要服务端新增
> 一条消息类型，设备端再加一条处理分支——现有代码没有为此预留半成品。

### 语音片段从哪来

`scripts/gen-presence-clips.py`：**解析 `presence_content.cc` 提取文案**（不是另存
一份），用 Windows SAPI 合成，再编码成 48 kHz 单声道 ogg/opus。

它同时生成 `main/standby/presence_clips.h`，所以**文案与语音不会各走各的**。
改文案后必须重跑脚本，否则链接期会因符号缺失而失败（这是有意的：宁可编不过，
也不要屏幕显示新文案、喇叭念旧文案）。

```powershell
# 需要 pip install av，以及 Windows 自带 SAPI
python scripts/gen-presence-clips.py
# 只改文件名/顺序、不重新合成时
python scripts/gen-presence-clips.py --header-only
```

片段规格（已用脚本逐包校验）：48 kHz / 单声道 / opus，**5581 个包全部为合法的
20 ms 帧**，与 `OggDemuxer::GetOpusPacketDurationMs()` 的判定一致。

## 5. 调试端点

| 端点 | 用途 |
| --- | --- |
| `GET /presence` | 当前判定与统计：`present`、`screen_off`、`read_ok/fail`、`greetings`、亮灭屏次数 |
| `GET /presence?greet=1` | **强制一次问候**，不受冷却限制。雷达未确认时用它验证「亮屏+出声+出字幕」 |
| `GET /radar?reg=0&count=16` | 读原始寄存器，用于确认型号 |

实机验证顺序建议：

1. 烧录后看串口：应有 `Device at 0x28 acknowledged, but its radar protocol is unknown`。
2. `GET /presence` → `read_ok` 不增长（因为 `Read()` 恒 false），符合预期。
3. `GET /presence?greet=1` → 屏幕亮、喇叭说话、顶部出字幕；`greetings` +1。
4. 拔掉底座重烧 → 仍能正常启动（优雅降级）。

## 6. Kconfig

| 项 | 默认 | 含义 |
| --- | --- | --- |
| `RICH_UI_PRESENCE_ENABLE` | y | 总开关。关掉后不编译任何 presence 代码 |
| `RICH_UI_PRESENCE_SCREEN_OFF_SEC` | 60 | 无人多久熄屏 |
| `RICH_UI_PRESENCE_GREET_COOLDOWN_SEC` | 180 | 两次问候的最短间隔 |

## 7. 已验证 / 未验证

**已验证（宿主机）**

- `idf.py build` 通过；`xiaozhi.bin` 3.01 MB，app 分区剩余 0.93 MB（23.6%）。
- 40 个片段符号已链接进 elf（20 条 × 起止各一）；片段字节确实在固件里。
- 5581 个 opus 包帧长全部合法。
- 20 条文案不超过 30 字（气泡最多 3 行、每行约 10 字）。

**未验证（需要真机）**

- 熄屏/亮屏的真实观感与延迟；
- 语音片段的实际音质与音量（只在宿主机验证了格式，没听过）；
- 字幕 8 s 与语音 10 s 的错位观感；
- 底座拔掉后的降级行为。

**已知未处理**

- `scripts/tests` 有 12 个 error（`test_build` / `test_ci_selection` / `test_ogg_demuxer`），
  **本轮未查明是否与本次改动有关**。看起来集中在构建脚本与 CI 选择逻辑，与
  presence 无关，但接手时应当先在干净的 HEAD 上跑一遍确认基线。
- 新增的 C/C++ 文件**未跑 clang-format**（本机未找到 `clang-format` 可执行文件）。
  提交前建议执行 `clang-format -i`。
