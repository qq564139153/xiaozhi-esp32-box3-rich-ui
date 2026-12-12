# 08 项目进度台账

最后更新：2026-12-12 18:50（Asia/Shanghai）— 电池缺陷实机验证 + 注释改中文（§5.6）

> 历史审计基线：2026-12-12 13:40（Asia/Shanghai）

- 审计对象：`HEAD`（工作树含本轮富 UI 升级改动）
- 审计方式：git 边界 → 里程碑表 → 固件二进制反证 → 串口/截图/`/state` 实机取证 → 逐条对齐
- 结论：**M0–M3 完成且实机可用；M4 约 75%；M5 未开始**

本文件是**唯一进度事实来源**。`04-roadmap.md` 是计划，`06-acceptance.md` 是验收记录，
两者若与本文件冲突，以本文件为准。

## 0. 本文件与 AI 知识库的分工

进度**只写这里**，不写进任何跨项目的 AI 技能库。判断标准：**这条信息换个项目还成立吗？**

| 内容 | 落点 |
| --- | --- |
| 里程碑状态、实机证据、待修 `file:line` | **本文件** |
| 计划范围（估时、依赖、工作项拆分） | `04-roadmap.md` |
| 构建/烧录/实机日志流水 | `06-acceptance.md` |
| 失败根因与可复用经验 | `07-session-retrospective.md` |
| 调试工具链（脚本、端点、取证流程） | `11-debug-toolchain.md` |
| 跨项目通用方法 | AI 知识库技能 |

更新本文件时，**不要**同时往技能库里抄一份状态表——那会立刻产生两个真相。

---

## 1. 里程碑总状态

| 阶段 | 状态 | 关键事实 |
| --- | --- | --- |
| M0 文档基线 | ✅ 完成 | `docs/rich-ui/` 11 份文档 + mockups |
| M1 UI 骨架 | ✅ 完成 | `RichUiDisplay` + 13 个 `UiScene` |
| M2 待机 + 时间/天气 | ✅ 实机通过 | SNTP `CST-8`、Open-Meteo、静置 60 s 进环境模式 |
| M3 对话场景 + 触摸 | ✅ 完成 | GT911 探测成功；字幕重叠已修（见 §5） |
| M4 打磨 + 验证 | ⚠️ 约 75% | 字体/OTA/截图/手势注入完成；24 h 长稳、4 组合矩阵未做 |
| M5 发布 | ❌ 未开始 | 无 tag、无 release、根 `README.md` 仍是上游原版 |
| M6 雷达交互 | ✅ 雷达读通、按时间/天气/位置拼句问候已真机跑通；⚠️ 熄屏观感/音质待人工验证；⚠️ 快捷面板「雷达聊天」开关仅写好代码、未编译未烧录 | AT581x，存在信号 GPIO21；强制问候 25 次 + 复位压测 6 轮无崩溃。60 s 熄屏需人离开 70 s 验证。见 [`14-presence.md`](14-presence.md) |

---

## 2. 本轮（2026-12-12）新增能力

这一轮把 UI 从「能用的状态面板」升级为「像小 OS 的交互界面」，并重做了机器人形象。

### 2.0 雷达交互（2026-12-12 追加，已在真机读通）

新增 `main/standby/presence_*`、`dock_radar.*`、`main/assets/presence/*.ogg`，
完整说明见 [`14-presence.md`](14-presence.md)。要点：

- **雷达已确认**：底座 `0x28` 是 AirTouch **AT581x** 5.8 GHz 雷达，**存在信号在
  GPIO21（高电平有效）**，I2C 只用于配置。上一版「`0x28` 无公开资料、需读 I2C
  寄存器」的结论是错的（当时只搜了寄存器布局，没搜「这块底座的雷达是什么」）。
  驱动改为读 GPIO21，不写任何 I2C 寄存器。
- **已实现**：有人恢复亮度、无人 60 s 熄屏（非 idle 不熄屏）、问候（语音 + 字幕，
  离开 30 s 后再出现才算「到来」）、`/presence` 与 `/radar` 调试端点（含各任务栈余量
  `stack_free`）。**问候内容（12-12 晚改）**：原 20 条互不相关的整句（笑话/知识/假期…）
  被替换为按**当前时间、当前天气、当前位置**拼出来的一句话（如「晚上好，广州现在在下雨，
  有点凉，出门记得带伞。」），由 38 个预生成片段按顺序拼播，字幕同源。9 组伪造/真实上下文
  的串口日志与预期一致（证据 `tmp/logs/presence-compose-cases.txt`，脚本
  `tmp/greet-compose.ps1`）；音质与字幕缺字**未人工确认**。
- **快捷面板「雷达聊天」开关（仅写好代码，未编译、未烧录、未验证）**：顶部下拉面板新增第
  三个按钮，NVS 持久化（`presence`/`greet_on`，缺省开），只关问候，亮屏/熄屏不受影响。
  新字符集已重跑 `scripts/gen-rich-ui-fonts.ps1`；该脚本同时修了「把中文注释也收进字库」
  导致字形 909、固件多约 250 KB 的问题（现 352）。**待办**：编译、烧录，用
  `/presence?chat=0` + `?arrive=1` 验证关闭后不出声，重启后开关状态保持，并截图确认第五个
  按钮「雷达聊天」四个字在 52 px 宽的按钮内不被裁。
- **实机排查出的两个缺陷（均已修，详见 14 §6）**：
  1. **LVGL 任务栈只剩 68 字节**（7168 字节默认栈），一帧稍重就写穿栈、踩坏相邻
     TCB，崩溃出现在调度器里、远离原因，且异常类型各异。新增
     `RICH_UI_LVGL_TASK_STACK`（默认 12288），修复后余量 5184 字节。
     此缺陷早于雷达存在（旧日志里就有 1 次），雷达/问候只是让它更常暴露。
  2. **问候片段格式错**：48 kHz/20 ms/混合模式的片段让解码器重开并重采样，
     强制问候第 1 次就崩。现固定为与解码器默认一致的 24 kHz/60 ms/纯 SILK。
  另有 **`PlaySound` 卡主任务 3～9 s**（实测），已改为后台任务播放。
- **语音是预生成的**：运行时 esp-tts 放不下（音色库 3.49 MB，app 分区仅余
  1.23 MB），且协议里没有任何「让服务器念文本」的设备→服务器消息。
  38 个片段共约 161 KB（旧整句方案 20 条约 262 KB），由 `scripts/gen-presence-clips.py`
  解析 `kFragments[]` 后生成。
- **真机验证**：强制问候 25 次 + 复位压测 6 轮 0 崩溃（修复前复位压测 1/6）；
  `/presence` 的 `level`、`rising_edges` 随动作变化；`xiaozhi.bin` 3.04 MB，
  app 分区剩余约 0.96 MB（24%）。
- **界面标识（已真机验证）**：有人时状态栏时钟左侧显示小人图标；雷达问候字幕底部显示
  雷达图标（同心圆绘制）。`/state` 的 `presence_icon`/`radar_badge` 与截图一致，
  证据：`tmp/captures/radar-icon-on.jpg`、`radar-greet.jpg`、`radar-after.jpg`。
  说明见 [`14-presence.md`](14-presence.md) 「界面上的雷达标识」。
- **仍待人工验证**：60 s 无人熄屏的观感（测试时一直有人走动）、语音音质、
  字幕与语音时长错位观感、底座拔掉后的降级。

### 2.1 顶部状态栏（常显）

`main/display/rich_ui/rich_ui_display.cc` `BuildStatusBar()`

| 位置 | 内容 |
| --- | --- |
| 左 | 网络图标 + 品牌/SSID/城市（环境模式显示城市） |
| 中 | 时钟 `HH:MM`，**常显**（不再只在 idle 时出现） |
| 右 | 音量/静音图标；电池图标**仅在 `Board::GetBatteryLevel()` 返回 `true` 时出现**（BOX-3 装底座后经 GPIO10 分压读到电量，见 §5.6b；无底座时隐藏） |
| 中右 | 下拉手柄（chevron），提示状态栏可滑动 |
| 中左 | 小人图标：雷达判定「有人」时显示，无人隐藏 |

### 2.2 顶部下滑快捷控制面板

`main/display/rich_ui/quick_panel.{h,cc}`（新增，约 700 行）

- **Overlay 实现**：面板是 `root_` 的兄弟节点，不是场景。打开面板时下层场景**不销毁、不重建**。
- **跟手拖动**：`LV_EVENT_PRESSING` 把手指位移直接映射到面板 y。
- **吸附判定**：松手时越过半程则展开，否则收起；有速度时按方向优先。
- **内容**：抓取条、时钟、Wi-Fi/电量、4 个快捷开关（静音/夜灯/刷新/收起）、亮度滑块、音量滑块。
- **硬件桥接**：亮度写 `Backlight::SetBrightness(..., permanent=true)`，音量写 `Codec::SetOutputVolume`，两者都会持久化。
- **静音记忆**：静音时保存当前音量，取消静音恢复原值（`saved_volume_` 成员，不是函数静态）。

实机验证：`/state` 的 `quick_panel_open`、`quick_panel_y` 字段可直接断言，见 `11-debug-toolchain.md`。

### 2.3 机器人形象重做

`main/display/rich_ui/avatar.{h,cc}`

按需求「有手有角、头顶小啾啾会动、挤眉弄眼、手脚做动作、适合 5 岁孩子」：

| 部件 | 实现 |
| --- | --- |
| 小啾啾 | 细杆 + 圆球，`Tick()` 里做相位滞后的左右摆动 + 呼吸发光 |
| 手脚 | 两条手臂 + 手掌圆点、两条腿 + 脚掌，均可旋转 |
| 眉毛 | 一对短横条，**用高度/长度/位移表达情绪，不用旋转** |
| 腮红 | happy/angry/sad/confused 时显示 |
| 眼睛 | 高光点，眨眼时自动隐藏 |
| 手势 | 待机每 6–14 s 随机做一个动作（挥手/举双手/叉腿/摇摆） |
| 点击反馈 | 抬手 + 睁大眼 + 啾啾高亮 |

表情覆盖 `neutral/happy/laughing/funny/loving/sad/crying/cancel/angry/sleepy/surprised/shocked/confused/winking`，未知值回落 neutral。

**Kconfig 可自定义**（`main/Kconfig.projbuild` → `menu "Avatar appearance"`）：
头型（3 种）、眼型（3 种）、主色、强调色、面罩/腮红/天线/胸灯开关。

自定义**已实机验证**，不是只声明：设 `STYLE=2 / EYE=1 / PRIMARY_COLOR=0xFFB86C`
后烧录，头型变方、眼睛变椭圆、眼睛/手掌/脚掌/围巾全部变橙
（对比图见 `02-ui-spec.md` §6.5 与 `mockups/actual/live-avatar-custom.jpg`）。

### 2.4 环境模式按规范重排

| 项 | 规范（§5.5） | 现在 |
| --- | --- | --- |
| 大时钟 | 48 px，`x=16,y=38` | ✅ 真 48 px 字体（不再 `transform_scale`） |
| 日期 | “12月11日 周四” | ✅ 中文格式 + 星期 |
| 天气卡 | `112×184` | ✅ |
| 最高/最低/湿度 | 三行独立 | ✅ |
| 迷你人物 | 约 72×77 | ✅ |
| 「我在这儿」气泡 | 有 | ✅ |
| 底部提示 | 中文，10 s 淡出 | ✅ |
| 进入动画 | 300 ms 淡入 | ✅ 180 ms |

### 2.5 交互修正

| 项 | 修正 |
| --- | --- |
| 天气卡 30 s 冷却 | ✅ 冷却期内提示剩余秒数 |
| 场景切换淡入 | ✅ 180 ms，且会先取消在飞动画 |
| 通知时长 | ✅ 上游的 30 s 钳制到 1–8 s，避免长期遮挡 |
| 滑动手势不误触对话 | ✅ 拖动开始即武装 tap guard（600 ms） |

---

## 3. 固件与源码的一致性（历史结论，仍有效）

曾怀疑「改了源码但没重新烧录」，用四招交叉验证，**结论：设备上运行的固件就是当前 HEAD 的代码。**

| 验证手段 | 结果 |
| --- | --- |
| 新版字体字形字节串在 `xiaozhi.bin` 中检索 | 命中 |
| 旧版字体同法检索 | 不命中 |
| `xiaozhi_flashed.bin` 与 `xiaozhi.bin` 逐字节 diff | 仅 65 字节不同（ELF SHA256 字段 + 尾部哈希） |
| 两者 AppDescr（`0x30` 版本 / `0x70` 时间） | 同一次构建 |
| 重新 `idf.py build` | 通过，与设备同尺寸 |

本轮改用 `scripts/flash-and-capture.ps1` 自动记录 `build/xiaozhi.bin` 的 SHA256 与 mtime，
每轮证据都带固件指纹，见 `tmp/logs/<tag>-firmware.txt`。

---

## 4. 实机证据（2026-12-12 本轮）

串口（`tmp/logs/*-serial.txt`）：

```text
I EspBox3Board: Detected GT911 touch at 0x14
I RichUiDisplay: LVGL touch input registered
I SnapshotServer: Validation endpoints on port 8080: /snapshot.jpg /touch /state
I StandbyService: SNTP started with timezone CST-8
I WeatherClient: Weather updated: 22.0 C, code=51, humidity=66%
```

`/state` 端点（本轮新增，可直接断言行为）：

```json
{"scene":"standby","quick_panel_open":true,"quick_panel_y":0,"quick_panel_h":205,
 "time_valid":true,"weather_valid":true,"weather":"毛毛雨 22C 66%",
 "brightness":86,"volume":90,"free_heap":12577527}
```

已验证的交互链路：

| 操作 | 断言 | 结果 |
| --- | --- | --- |
| 状态栏下滑 | `quick_panel_open: false → true`，`scene` 不变 | ✅ |
| 点「静音」 | `volume: 90 → 0`，图标变静音 | ✅ |
| 再点「静音」 | `volume: 0 → 90`（恢复原值） | ✅ |
| 点人物 | `scene: standby → listening` | ✅ |
| 说话中截图 | 字幕分两行不重叠 | ✅ |
| 连续 8 帧抓取 | 帧大小 11–13 KB 稳定，无骤降 | ✅ |

---

## 5. 本轮修复的缺陷

### P0-A 字幕重叠（已修）

原实现把用户行和助手行塞进同一个 `300×66` 气泡：用户 `TOP_LEFT` 占 `0..28`，
助手 `BOTTOM_LEFT` 固定高 42 占 `12..54`，**重叠 `12..28`**，且 42 只容 1.5 行。

现在改为**两个独立气泡**：用户 `y=104` 高 32，助手 `y=140` 高 66（容 3 行）。

### P0-B 环境时钟位置（已修）

原实现用 `transform_scale(512)` 放大 16 px 字体，LVGL 缩放以左上为锚点，
导致数字右移侵入天气卡。现在生成真正的 48 px Montserrat 字体（`rich_ui_font_clock_48.c`）。

### P1 环境提示英文硬编码（已修）

`"Tap weather to refresh"` → `"轻触屏幕 或 说「你好小智」"`，并在 10 s 后淡出。

### P2 天气卡无冷却（已修）

30 s 冷却，冷却期内提示 `天气刚更新，N 秒后可再试`。

### P3 环境布局偏离规范（已修）

见 §2.4。

### P4 聊天文字刷新导致整屏闪烁（已修）

**这是本轮最影响观感的问题**：每收到一句 assistant 文本，屏幕整体闪一次。

根因：`SetChatMessage()` 调用了 `ApplyScene()`，而 `ApplyScene()` 包含 180 ms 淡入
（先把 `opa` 设为 `TRANSP` 再动画到 `COVER`）。每句字幕都触发一次整屏淡入。

修复：新增 `UpdateBubbleVisibility()`，只切两个气泡的 `HIDDEN` 标志；
`SetChatMessage()` 不再走场景切换。`SetStatus()` 同理（上游调用极频繁）。

### P5 快捷面板从控件区上滑无法收起（已修）

滑块吞掉按压，垂直滑动被解释成改值——实测把亮度从 86 改成 35、音量 90 改成 41。

修复：滑块设为不可点击，面板统一接管指针；首次决定性移动判定轴向
（水平=调值，垂直=拖面板）。

### P6 点击人物后屏幕空白（已修）

`FadeInScene()` 在旧动画未结束时又启动新动画，视图卡在低透明度。
修复：启动前 `lv_anim_delete(view, nullptr)`，并加 `completed_cb` 兜底设为 `COVER`。

### P7 场景切换把面板埋掉（已修）

`ApplyScene()` 会把当前场景 `move_foreground`，把已打开的面板压到下面。
修复：每次场景切换后重新 `RaiseAbove()`；若切到对话场景则主动 `Close()`，
但面板刚打开 400 ms 内不关（避免「下滑打开瞬间被对话关掉」）。

### P8 亮度/音量滑块无法拖动（已修）

为了让「从控件区上滑也能收起面板」，曾把滑块设为不可点击、由面板统一接管指针。
结果**滑块彻底拖不动了**——用户反馈的正是这个。

修复：滑块恢复为普通 LVGL 滑块（`LV_OBJ_FLAG_CLICKABLE`），
面板收起改由顶部**专用抓取条**负责，两者不再争抢同一段手势。

### P9 夜灯关闭后亮度回不到原值（已修）

原实现关闭夜灯时调用 `ReadBrightness()`，读到的是**已被压暗的 20**，
于是屏幕永远停在 20%。

修复：进入夜灯时把当前亮度存进成员 `brightness_before_night_`，关闭时精确还原；
且夜灯的调暗用 `SetBrightness(..., permanent=false)`，重启后不会仍然是暗的。
另外 `UpdateStatusBar()` 不再在夜灯期间把硬件亮度回推给滑块。

### P10 天气关闭组合无法编译（已修）

构建矩阵暴露：`CONFIG_RICH_UI_WEATHER_CITY` 依赖 `RICH_UI_WEATHER_ENABLE`，
关掉天气后城市字符串消失，`weather_client.cc` 与 `rich_ui_display.cc` 编译失败。

修复：
1. `RICH_UI_WEATHER_CITY` 去掉 `depends on`——状态栏和环境模式即使没有天气也需要城市名。
2. `weather_client.cc` 只在 `CONFIG_RICH_UI_WEATHER_ENABLE` 时加入 `CMakeLists.txt`。
3. `standby_service.cc` 的 `#include "weather_client.h"` 移入条件编译。

> 注意：改 Kconfig 后必须 `idf.py reconfigure` 重新生成 `sdkconfig.h`，否则改动不生效。

### P11 面板开合状态与屏幕不一致（已修）

多次调整后出现「`/state` 说已打开、实际没开」和「上滑收不起来」。

根因有两个：
1. `AnimateTo()` 也在写 `open_`，与 `Open()/Close()` 竞争，动画一旦晚于调用结束就覆盖状态。
2. 开合判定试图同时考虑「拖动距离」和「拖动方向」，在起点位于面板内部时算错。

修复：
- **`open_` 只由 `Open()/Close()` 写**，`AnimateTo()` 只负责像素。
- 判定改为**方向 + 起手区域**单一路径：状态栏起手只能开，面板内起手只能关。
- `Close()` 立即生效（不再依赖动画终帧），并显式 `add_flag(HIDDEN)`。

---

### P12 滑块触摸目标过小（已修）

滑块视觉轨道只有 8 px 高，远低于规范 §12 要求的 44 px 触摸目标。
实测手指（以及注入的触点）只要偏离轨道几个像素，按压就落到面板上而不是滑块上，
表现为「拖了半天没反应」。

修复：`lv_obj_set_ext_click_area(slider, 14)`，把可点击区域上下各扩 14 px，
外观仍是细轨道。实机验证双向拖动：`100 → 17 → 89`、`24 → 91`。

---

### P13 聆听光晕与头部不同心、形状不匹配（已修）

对话状态下机器人头像外面那圈聆听光晕「是歪的」，而且形状不对。

两个独立缺陷：
1. **不同心**：环用硬编码 `(8,20) 116×100`，与缩放后的头部（实际 `19,18 104×93`）
   不共心，左侧偏 11 px、顶部偏 5 px。
2. **形状不匹配**：圆角取 `head_h / 2`，把圆角矩形头包成了一个**胶囊形**，
   与头部的圆角矩形是两种不相干的形状。

修复：
- `AvatarWidget::HeadBounds()` / `HeadCornerRadius()` 暴露头部真实几何；
- 环的位置与尺寸由头部推导，四周对称外扩 5 px；
- 圆角 = 头部圆角 + 5 px，保持同一轮廓；
- 原点取自 `Create()` 的入参，**不是** `lv_obj_get_x(root_)`——
  LVGL 在下一轮布局才应用对齐，构建期读对象坐标会得到 0，环会整体偏移。

实机验证：头部中心 `(71, 64.5)`、环中心 `(71, 64.5)`、环圆角 `32`（头部 27+pad）。
`/state` 新增 `avatar_head`、`pulse_ring`、`pulse_ring_radius` 三个字段供断言。

---

## 5.1 最终实机回归（2026-12-12 15:12）

| 交互 | 断言 | 结果 |
| --- | --- | --- |
| 状态栏下滑 | `quick_panel_open: false→true`，`quick_panel_y: 0` | ✅ |
| 拖动亮度滑块（双向） | `24 → 91`、`100 → 17 → 89` | ✅ |
| 夜灯开 | `91 → 20` | ✅ |
| 夜灯关 | `20 → 91`（精确还原） | ✅ |
| 静音 | `81 → 0` | ✅ |
| 取消静音 | `0 → 81`（精确还原） | ✅ |
| 面板内上滑 | `quick_panel_open: true→false` | ✅ |
| 点人物 | `scene` 进入对话；头像手势动画运行 | ✅ |
| 连续帧差异 | 头像区域 2200–2900 px 变化，大小交替 = 手势/呼吸 | ✅ |
| 连续 8 帧抓取 | 帧大小 11–13 KB 稳定，无骤降 | ✅ |
| 环境模式 | 48 px 时钟 / `12月12日 周六` / 三行天气卡 / 中文提示 | ✅ |

固件身份：`build/xiaozhi.bin` `0x2B3720`，SHA256 `806BAFEB…`，
与烧录到设备的固件一致（`tmp/logs/final2-firmware.txt`）。

构建矩阵：富 UI 开/关、**天气关**、**触摸关**、**无 assets** 全部编译通过；
主配置 `0x2B3720`，应用分区余量 31%。

---

## 5.2 本轮修复：哭脸嘴 + 天气页全身头像（2026-12-12 16:55）

用户反馈：页面机器人头像的嘴是**向下弯的哭脸**，需要修复；同时天气待机页的头像缺少
小啾啾、身体和手脚，希望像聊天页一样是全身可爱形象并会动。

### 缺陷 1：嘴变成哭脸（根因：`SetSmileCurve` 抛物线符号反了）

`main/display/rich_ui/avatar.cc` 的 `SetSmileCurve()` 用 7 个点拼弧形笑嘴：
```cpp
const int y = base_y - static_cast<int>(depth * (1.0f - t * t));  // 旧代码
```
`1 - t²` 在中心 (`t=0`) 最大，减去 depth 让中心 y **变小**。LVGL 中 +y 向下，
所以中心被抬高、两端低 → 实机呈现**向下弯的哭嘴**。修法：把减号改成加号，
让中心 y **变大**（更低），并统一以 `kVisorW/2` 为对称中心、`kMouthY` 为两端基准：

```cpp
const int y = end_y + static_cast<int>(depth * (1.0f - t * t));  // 新代码：中心下沉 = 微笑
```

**客观验证**（像素分析 `tmp/verify-smile.py`，4 帧一致）：
```
dot clusters L->R: y = 101.4, 104.5, 106.9, 104.5, 101.4
ends avg y=101.4   centre y=106.9   -> SMILE (downward)
```
中心比两端低 5.5 px，确认为向上的微笑弧，且左右完全对称。

### 缺陷 2：天气页头像只有头、无小啾啾/身体/手脚/动作

`BuildAmbientView()` 原先手写了一个 54×46 的「迷你头」，只有眼/眉/嘴/腮红，
与聊天页的完整 `AvatarWidget` 是两套代码，形象不一致也没有身体动作。
按 `embedded-ui-architecture` 的「组合优于继承 + 单一 Widget 复用」原则，
改为直接复用 `AvatarWidget`（同一套小啾啾、身体、手、脚、眨眼、手势引擎），
以 `scale=0.42` 绘在环境视图 `(12,114)`：

```cpp
ambient_avatar_ = std::make_unique<AvatarWidget>();
ambient_avatar_->Create(ambient_view_, 12, 114, 0.42f);
```

`TickEffects()` 仅在环境场景可见时调用 `ambient_avatar_->Tick()`，单一时钟驱动。
删除了旧的 `ApplyMiniMood()`/`TickMiniAvatar()` 及 8 个 mini 指针字段（净减约 100 行重复代码）。

**客观验证**（`tmp/verify-ambient-avatar.py`，5 帧）：
- 小啾啾区域 mint 像素 = 64（有头顶天线球）
- 下身/手脚区域 mint 像素 = 170（有手和脚）
- 面部区域 mint 像素 = 274（有眼睛和嘴）
- 连续帧头像区域变化 53–174 px（呼吸/手势动画在运行）
- 帧大小 13.9–14.1 KB（比之前仅头部的 12 KB 更大，内容更丰富）

### 固件身份
- `build/xiaozhi.bin` `0x2B60F0`，SHA256 `8427EC27…`，已烧录到 COM4，分区余量 31%。
- `/state` 实机返回 `scene=standby`、`free_heap≈12.5MB`、无崩溃标记。

---

## 5.3 笑嘴重做：连续曲线 + 三页统一（2026-12-12 17:00）

用户反馈两点：① 三个页面的机器人嘴不一致；② §5.2 的 7 点笑嘴是「点点点」，不精致、不优雅。

**根因**：§5.2 修好了方向，但仍是 7 个独立圆点拼弧——实机上读成省略号，且在不同缩放下
点距不同；同时说话态切回矩形条、聆听态换了颜色与宽度，三处看起来像不同嘴型。

**修法**（`avatar.cc` / `avatar.h`）：
- 用 LVGL 9 的 `lv_line`（`LV_USE_LINE=y`）+ 13 个抛物线采样点画**一条连续曲线**，
  圆头线帽、3px 线宽（按 scale 缩放）。`smile_points_` 改为成员数组，因为
  `lv_line_set_points_mutable()` 只保存地址。
- `SetSmileCurve()` 是唯一画笑嘴的入口，被三个场景复用：待机/聊天页的 `avatar_`、
  天气页的 `ambient_avatar_`、说话态的开口动画都调用它，**形状处处一致**；
  说话仅让曲线变宽变深，聆听仅换色，**不再出现矩形条嘴**。
- `ApplySmile()` 只负责非微笑情绪（sad/angry/surprised/thinking）的矩形条，与曲线互斥。

**客观验证**（像素分析，`tmp/verify-line-smile.py`）：
```
待机页: mint x=54..89, span=36, covered=36, gaps=0
        ends y=(102.0,102.0)  centre y=107.5  -> SMILE continuous
天气页: 两端 y≈176, 中心 y≈178（同款曲线按 0.42 缩放）
```
连续覆盖 36/36 列、0 间隙、中心下沉 5.5px = 精致的连续笑弧；三页使用同一方法，天然一致。

固件身份：`build/xiaozhi.bin` `0x2B6190`，SHA256 `554E5A7C…`，已烧录到 COM4，分区余量 31%。
证据帧：`mockups/actual/live-smile-line.jpg`（待机）、`live-ambient-line-smile.jpg`（天气页）。

---

## 5.4 嘴巴重设计：参考图的「碗形嘴 + 小舌头」（2026-12-12 17:45）

用户提供官方形象参考图：嘴是**填充的碗形**（平顶、圆底、内含小舌头），说话时碗开合，
惊讶是圆「o」，难过/生气是倒扣的「∩」。细线弧（§5.3）仍被认为「不精致、没有说话感」。

**新机制**（`avatar.cc` 的 `ApplyMouthShape()`，一个函数画所有嘴）：
- 一个**圆形子对象**放进**裁剪盒**（`clip_corner`）：露出圆的**下帽**=开口笑碗，
  露出**上帽**=皱眉，`depth >= width` 露出整圆=惊讶「o」。
- 舌头是圆内底部居中的小半圆（宽=碗宽 2/5、高=碗深 1/2），被圆的裁剪限制在嘴内。
- **说话感**：`Tick()` 里每 200ms 切换 `depth`（6↔15）与宽度（24↔34），碗像真说话一样开合，
  开口时露舌头、换强调色。
- 三页（待机/对话/天气）与全部情绪共用这一个函数，形状处处一致。

**客观验证**（像素扫描实机帧 `tmp/captures/bowl2-01.jpg`，只扫面部内部 `x=35..105`）：

```
y=103: x=59..84  width=26  n=26   ← 平顶，全宽
y=105: x=60..83  width=24  n=24
y=108: x=62..81  width=20  n=20
y=109: x=63..80  width=18  n=12   ← n < width，中央缺口（舌头占位）
y=110: x=64..79  width=16  n=8
y=111: x=66..77  width=12  n=4    ← 圆底收窄
```

判读：宽度自上而下单调收窄 = **圆底**；`n < width` 从 y=109 起 = **底部中央中空**（舌头）。
这正是「平顶 + 圆底 + 小舌头」的碗形，与参考图一致。

第一版舌头取 `w/2` 太大，实机变成粉色团；改为 `w*2/5 × d/2` 后与参考图一致。

固件身份：`build/xiaozhi.bin` `0x2B5FE0`，分区余量 31%（SHA256 `02005C26…`）。
设计依据：用户提供的官方形象参考图 `mockups/reference/avatar-expression-reference.png`。
证据帧：`mockups/actual/live-bowl-smile.jpg`（待机）、`live-ambient-bowl-smile.jpg`（环境）、
`live-listening-bowl.jpg`（聆听态同形状）、`user-ambient-bowl-smile.jpg`（用户实拍环境页）。
未验证：说话开合动画的实机连拍（安静环境无法自然触发 TTS 回复）；机制与已验证的两态相同。

### 5.4.1 三次迭代的教训（不要重复）

同一个嘴改了三版，每版都被实机否决，原因值得记下来：

| 版本 | 做法 | 实机否决原因 |
| --- | --- | --- |
| 1 | 圆角矩形 + 大圆角伪造弧线 | 读作「一条横杠」，不是嘴 |
| 2 | 7 个圆点排抛物线 | 点距大于点径，读作省略号「...」 |
| 3 | `lv_arc` 指示器 | 笔画从弧心起算，跑到眼睛上 |
| 4 | `lv_line` 连续曲线 | 曲线有了，但没有体积感，说话只能改宽度 |
| **5（现行）** | **圆 + 裁剪盒** | 通过 |

共同教训：**低分辨率下「形状」比「线条」可靠**。填充色块（碗）比任何描边都更容易被读成嘴。
另外每一版都必须**用像素扫描验收**——只看截图缩略图，前三版的失败都很容易被忽略。

---

## 5.5 天气卡内容整体下坠、与底框不居中（2026-12-12 18:10，已修）

用户反馈：天气页右侧信息整体偏下，湿度贴着卡底，云朵离卡顶又很高。

**实测根因**（`scripts/verify-weather-card.py tmp/captures/burst-6.jpg`）：

```text
卡边框 top=34 bottom=217 h=184
首行墨迹（云）距卡顶       32 px
末行墨迹（湿度）距卡底      3 px
上下余量差                29 px   -> NOT BALANCED
```

两个独立原因叠加：

1. **卡内元素用绝对 y 摆放**：图标盒 `y=10`、温度 `70`、天气词 `104`、
   最高 `132`、最低 `150`、湿度 `168`。6 个值各自挑的，没有一个由卡高 184 推导，
   所以只在某一组字体/某一个图标下才可能刚好，实测整体下沉。
2. **天气图标有隐形边距**：`WeatherIconWidget` 按方形设计画布画部件，
   56 px 盒子里雨的云只占 `y=21..50`——顶部 21 px 死区、底部 6 px。
   `lv_obj_align(TOP_MID, 0, 10)` 对齐的是**盒子**，于是视觉上云离卡顶更远。

**修法**：

- `rich_ui_display.cc` `BuildAmbientView()`：天气卡改成
  `LV_FLEX_FLOW_COLUMN` + `LV_FLEX_ALIGN_CENTER`，`pad_all=8`、`pad_row=4`，
  温度块与三行数字之间插 6 px 间隔层；**卡内不再有任何写死的 y**。
- `weather_icon.cc` 新增 `TrimToInk()`（`SetKind()` 末尾调用）：把 root 收缩到
  部件并集，并把部件移回原点。注意读的是 `lv_obj_get_style_x/width` 而不是
  `lv_obj_get_x/width`——LVGL 9 里后者要等下一次布局才有效，构建期读到 0，
  会把所有部件挤到原点。
- 图标外面包一个固定 36 px 高的槽位（`ambient_weather_icon_slot_`），
  固定槽位让温度不会随天气上下跳。

> 槽位高度踩过一次坑：最初按手算取 32 px，后来用
> `scripts/verify-weather-icon.py 56` 实算发现**多云是 36 px**（太阳 + 云叠放，
> 最高的不是雨），32 px 会被父容器裁掉（LVGL 默认裁剪子对象）。
> 现值 36 = 最高墨迹高度。各天气实测高度：晴 22 / 阴 20 / 雪 24 /
> 雨 29 / 雾 31 / 雷 34 / **多云 36** / 未知 18。

**客观验证**（`scripts/verify-weather-card.py`，3 帧全部一致）：

```text
首行墨迹距卡顶 17 px   末行墨迹距卡底 17 px   上下余量差 0 px  -> BALANCED
行间距 [11, 8, 19, 8, 9]：6 px 间隔层生效，两组信息分开
```

（中间版本 `pad_all=10` + 32 px 槽位时为 17/19、余量差 2 px，同样 BALANCED；
最终值把余量差降到 0。）

验证帧：`tmp/captures/card-head-ambient-*.jpg`（SHA256 `DB5EBED8…` 固件）与
`tmp/captures/card-recheck2-*.jpg`（其后的设备固件，同样 17/17、差 0 px）。
**两版固件都量过**，因为期间有并行工作烧录了电池槽修复，卡片布局未受影响。

> 量测踩坑：抓帧时**下拉面板是打开的**，脚本在 `x=197..306` 量到的是面板控件
> （高 80 px），报出 `NOT BALANCED`，看上去像布局回归。实际是场景不对。
> 现已给脚本加卡高校验（不符即报错退出），并在文档里写明抓帧前先查
> `/state` 的 `scene` 与 `quick_panel_open`。

交互回归（`/touch` 注入 + `/state` 断言）：

| 操作 | 断言 | 结果 |
| --- | --- | --- |
| 点天气卡图标区 `(252,60)` | `scene` 仍为 `ambient`（点击穿透到卡片，只刷新天气） | ✅ |
| 点卡外 `(40,215)` | `scene: ambient → standby` | ✅ |

固件身份：`build/xiaozhi.bin` `0x2B62C0`，SHA256 `DB5EBED8…`（本次构建），已烧录 COM4，分区余量 31%。
证据帧：`mockups/actual/live-ambient-card-sagged.jpg`（旧）/
`live-ambient-card-centred.jpg`（现在）。

---

## 5.6 下拉面板电池图标常显、状态栏不显示（2026-12-12 18:25，已修）

**用户反馈**：「只有顶部下拉页面有电池图标，其他页面顶部没有电池图标」。

**这是真缺陷，不是设计取舍。** 两处对同一个事实给出了相反的画面。

### 根因

`Board::GetBatteryLevel()` 在 BOX-3 上走 `main/boards/common/board.cc:45` 的默认实现，
直接返回 `false`（无电量计、电池电压未引到可读 ADC，见 `13-hardware-and-base.md` §2.2）。

| 位置 | 旧行为 | 原因 |
| --- | --- | --- |
| 状态栏 `battery_label_` | 空白 | `UpdateStatusBar()` 的 `else if (battery_icon_ != nullptr)` 永远不成立，标签保持创建时的空串 |
| 面板 `QuickPanel::battery_label_` | **显示告警电池图标** | `BuildHeader()` 创建时就写上 `BATTERY_ANDROID_FRAME_ALERT`；面板只在收到 `SetBatteryState(false, …)` 时才隐藏，而这句话被上面同一个 `else if` 挡住了，**永远发不出去** |

所以面板那一格从未被隐藏，停在占位字形上——正是 `UpdateBatteryLabel()` 注释里
明确说「不要画」的那个看起来像坏掉的图标。

### 修法

- `quick_panel.cc` `BuildHeader()`：电池标签创建后立即 `LV_OBJ_FLAG_HIDDEN`，
  只在 `SetBatteryState(true, …)` 到达时显示。
- `rich_ui_display.cc` `UpdateStatusBar()`：无电池分支改为**无条件**把
  「无数据」推给面板，用新成员 `panel_battery_cleared_` 去重（避免每秒重复 LVGL 写入）；
  有数据时复位该标志。原来的 `battery_icon_ != nullptr` 守卫只保留在状态栏自己的清槽动作上。
- `rich_ui_display.cc` `BuildStatusBar()`：状态栏电池槽同样默认隐藏，
  数据到达时才移除隐藏标志——状态栏此前靠「空串」表示无电池，
  与面板的「隐藏标志」两套机制并存，正是这次不一致的来源。

### 实机验证（2026-12-12 18:40，COM4）

固件 `build/xiaozhi.bin` `0x2B6310`，SHA256 `14C2C0FC…`（本节修复后的构建），已烧录，分区余量 31%。

`/state` 在面板关闭与打开两种状态下都返回：

```json
"battery":{"valid":false,"level":-1,"charging":false,
           "slot_hidden":true,"panel_slot_visible":false}
```

屏幕像素用 [`scripts/verify-battery-slots.py`](../../scripts/verify-battery-slots.py) 量
（当前会话的模型不能看图，所以「不显示」必须是测量值）：

| 帧 | 面板 Wi-Fi（对照） | 面板电池槽 | 状态栏第二槽位 |
| --- | --- | --- | --- |
| 修复前 `mockups/actual/live-quick-panel.jpg` | 109 | **150** | 0 |
| 修复后 `tmp/captures/panel-final-open.jpg` | 109 | **0** | 0 |

脚本对旧帧直接报 FAIL 并以退出码 1 结束，对新帧退出码 0。

### 一个量测陷阱（已写进脚本与 `11-debug-toolchain.md`）

无电池时音量图标会右移到 `-10`，正好落在状态栏电池槽的区域里，
所以**不能拿状态栏最右侧那一格断言电池**——那一格在两种情况下都有墨迹（约 102 px）。
可断言的是「第二槽位」：有电池时那里是音量图标，无电池时必须为空。

同理，面板没展开时「电池槽为 0」没有意义；脚本只在对照组 `panelWifi > 0`
（面板确实展开）时才对电池槽下结论。

换用带电量计的底座并覆盖 `GetBatteryLevel()` 后，同一路径会自动在两处同时显示电量，
UI 代码无需改动。

## 5.6b 底座电池图标：此前「读不到」是探测代码的错（2026-12-12 22:05，COM4 实机验证）

**用户判断**：底座有型号、充满会变绿，所以电池信息应该能读到。判断正确。

**根因**：旧 `/adc` 与启动探测把 GPIO 编号直接当 `adc_channel_t` 用。ESP32-S3 ADC1 通道 N =
GPIO(N+1)，于是「GPIO1/GPIO3」实际探的是 GPIO2（MCLK）/GPIO4（LCD DC），「GPIO10」是不存在的
通道 10（配置失败被 `continue` 吞掉）。真正的电池脚 **GPIO10（通道 9，约 4:1 分压）**从未被测过。
旧启动探测还会把 MCLK / LCD DC 引脚切成模拟输入，已一并删除。

**修法**：新增 `DockBattery`（`main/boards/espressif/esp32-s3-box-3/dock_battery.{h,cc}`），
用 `adc_oneshot_io_to_channel()` 映射、6 dB 衰减 + 曲线拟合校准、16 次采样取中间段平均、
锂电开路电压分段表换算电量；`EspBox3Board` 仅在底座总线有应答时创建它并覆盖
`GetBatteryLevel()`。UI 侧原本就按 `GetBatteryLevel()` 点亮图标，无需改动。

**验证**：
- 构建通过（`xiaozhi.bin` 0x2e7040，26% 余量）；新增 `.cc` 需先 `reconfigure`（CMake `GLOB` 不自动重扫）。
- 烧录 COM4 成功；串口 `DockBattery: Ready: GPIO10 -> ADC unit 0 channel 9, divider x4.00, calibrated=1`，无崩溃。
- `/adc`：`GPIO10=1008mV,pack=4032mV,level=81`；`/state`：`battery.valid=true`，两槽位可见；
  截图（`tmp/captures/dock-battery-02.jpg`）状态栏右上角出现电池图标。
- 3 分钟连续采样电压 4028~4036 mV，平坦。

**未验证**：充电中（闪电图标）与充满判定。AP5056 指示灯不接 MCU，只能靠电压走势推断，
需要真实插拔 USB / 放电过程来确认阈值；分压比 4.0 需万用表校准。

## 5.7 对话刷新仍整屏闪一下（2026-12-12 21:30，已修，COM4 实机验证）

现象：P4 修过之后，每次语音对话文字刷新时仍会整屏闪一下，体感像低帧率。

根因（P4 的第二层）：P4 只把 `SetChatMessage()` 从 `ApplyScene()` 里拿掉了，但
`stt` 到达时的 `SetScene(kThinking)`、`tts start` 的 `kSpeaking`、`tts stop` 回
`kListening` 仍各走一次 `ApplyScene()`。后者**无条件**把当前视图 `opa` 置 0 再淡入
180 ms，而 listening / thinking / speaking 其实都在同一个 `main_view_` 里，
视图根本没换。这三次淡入恰好与用户字幕、回答字幕出现同时发生，所以每刷新一轮对话
文字就整屏黑一下再淡回。单缓冲分条渲染下，带透明度的整视图还要离屏合成，帧率更低。

修法（`rich_ui_display.cc` / `.h`）：
- 新增成员 `shown_view_`，`ApplyScene()` 只在**真的换了视图**（系统页 / 对话页 /
  待机时钟页之间）时才隐藏旧视图、置顶、淡入；同一视图内切换只更新标题与头像表情。
- `UpdateBubbleVisibility()` 只在显隐状态真的变化时才调用 `add/remove_flag`
  （LVGL 对 HIDDEN 标志不判重，一律失效重绘）。
- `UpdateSubtitleLabels()` 文本没变就不重设 `lv_label_set_text`。
- `RemoveChatMessage()` 之后补一次 `UpdateBubbleVisibility()`，避免留下空气泡。

验证（实机，COM4，固件 SHA256 `541801EC…`，分区余量 24%）：
`scripts/sample-frames.ps1 -Tap` 注入点击后连采 16 帧，真实经历了
listening → speaking → listening → thinking，帧大小 10.9–16.9 KB 平稳，
**没有**降到 ~4 KB 的锯齿（旧行为的闪烁判据，见 `11-debug-toolchain.md` §6.1）。
证据：`tmp/captures/flicker-fix/`。

未验证：肉眼观感。`/snapshot.jpg` 走 LVGL 快照，反映的是控件树的透明度状态，
看不到面板实际的扫描/撕裂；若用户仍觉得有细微闪动，下一步怀疑
单缓冲（`width*20` 行）+ 无 VSYNC 的分条刷新，需要示波器或高速摄像确认。

---

## 6. 待办

1. **M4 缺口**：构建矩阵 4 种组合（富 UI 开/关、天气关、触摸关）**已全部验证**；
   「无 assets 分区」也已编译通过。仍未做的是 24 h 长稳与断网/弱网实测。
2. **24 h 长稳、堆曲线、帧率**未测。
3. **环境模式已验收**（2026-12-12 14:53）：48 px 大时钟、`12月12日 周六`、
   `我在这儿` 气泡、`112×184` 三行天气卡、中文提示、雨粒子、状态栏显示城市，
   截图见 `mockups/actual/live-ambient-fixed.jpg`。
4. **DOC-01**：根 `README.md` 仍是上游原版。
5. **M5**：打 tag、Release notes。

---

## 7. 环境备注（不要误判为回归）

- 必须先 `. C:\esp\esp-idf\export.ps1` 并设置 `PYTHONUTF8=1`，否则 `idf.py` 抛
  `TypeError: expected string or bytes-like object, got 'NoneType'`。
- Host 测试 `python -m unittest discover -s scripts/tests`：`Ran 185 tests,
  FAILED (errors=12, skipped=60)`（2026-12-12 18:35 复跑）。12 个错误全部位于
  `test_build` / `test_ci_selection` / `test_ogg_demuxer`，原因是 Windows 临时目录被占用、
  缺少 host C/C++ 工具链、系统 Git 不支持 `git init -b`。**与本项目显示/待机模块无关。**
- 本机没有 `clang-format`。用 `pip install clang-format` 装到运行时 Python 下即可
  （本轮装的是 23.1.5）；`quick_panel.cc/.h` 有 21 + 1 处**既有**格式违规，
  不在本轮触碰的行上，未做批量格式化。
- `flash-and-capture.ps1` 不给 `-Port` 时会猜「编号最大的串口」，本机猜成了 COM5
  （实际设备在 COM4），表现为 `Failed to connect to ESP32-S3: No serial data received`。
  **烧录失败先确认端口**，不要当成固件问题。
- 设备 IP 会变化。用 `scripts/flash-and-capture.ps1` 自动从串口日志解析。
- 首次联网后天气请求可能因系统时间未同步而 TLS 握手失败，60 s 后自动重试成功。
