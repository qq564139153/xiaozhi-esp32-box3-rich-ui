# 09 UI 交互思维导图（目标 / 实机 / 差距）

> 本文件是**导航层**：把 `02-ui-spec.md`（目标）与 HEAD 实际实现（代码 + 实机）
> 放在同一张图上，便于按图开发。规范细节仍以 `02-ui-spec.md` 为准，进度以
> `08-progress.md` 为准；本文件只负责「哪里对不上、下一步改哪一处」。

> **2026-12-12 更新**：本轮已完成顶部状态栏、快捷控制面板、机器人形象重做，
> 并修复了本文 §4 列出的全部 P0–P3 项。当前实机状态见下方新图。

## 0. 当前实机状态（2026-12-12 验收）

| 场景 | 实机截图 |
| --- | --- |
| 待机（新机器人：手脚 + 小啾啾） | ![待机](mockups/actual/live-standby-robot.jpg) |
| 快捷控制面板（下滑 Overlay） | ![快捷面板](mockups/actual/live-quick-panel.jpg) |
| 夜灯模式（亮度 20%，按钮点亮） | ![夜灯](mockups/actual/live-night-mode.jpg) |
| 环境模式（48px 时钟 + 规范天气卡） | ![环境](mockups/actual/live-ambient-fixed.jpg) |
| 回答中（气泡分离，不闪烁） | ![回答](mockups/actual/live-speaking-fixed.jpg) |

## 1. 三份可视化产物

| 产物 | 用途 | 生成方式 |
| --- | --- | --- |
| [`mockups/ui-scenes.png`](mockups/ui-scenes.png) | **目标** 6 个核心场景草图 | `mockups/render_mockups.py` |
| [`mockups/ui-target-vs-actual.png`](mockups/ui-target-vs-actual.png) | **目标 / 代码 / 实机** 三列对照 | `mockups/render_actual.py` |
| [`mockups/actual/`](mockups/actual/) | 实机原始截图与逐场景渲染 | 见 §6 |

![目标 vs 代码 vs 实机](mockups/ui-target-vs-actual.png)

三列对照图的判读方式：第 2 列（代码实际）由 `render_actual.py` 按源码坐标绘制，
不是臆想；第 3 列（实机）是从设备 `/snapshot.jpg` 抓的真实帧。**第 2、3 列一致
而第 1 列不同 = 代码偏离规范；第 2、3 列不同 = 渲染/字体层面的新问题。**

---

## 1. 全局思维导图（场景 → 视图 → 控件）

```mermaid
mindmap
  root((小智 BOX-3 富 UI))
    画布 320x240
      状态栏 0..26
        network_label_ 左
        status_label_ 中
        mute_label_ 右 -52
        battery_label_ 右 -8
      内容区 26..232
      底部安全 232..240
    三个视图容器
      main_view_ 对话/待机复用
        AvatarWidget 16,46
        main_title_label_ 146,24
        main_detail_label_ 146,62
        main_hint_label_ 底部居中
        subtitle_box_ 10,138 300x66
          user_text_label_ TOP_LEFT
          assistant_text_label_ BOTTOM_LEFT
        pulse_ring_ 7,69 134x104
        wave_bars_ x5 160+i*16
        thinking_dots_ x3 170+i*20
      ambient_view_ 环境模式
        ambient_clock_label_ 18,10
        ambient_date_label_ 18,86
        ambient_city_label_ 214,18
        weather_card_ 192,42 116x104
          WeatherIconWidget 30px
          weather_label_ 气温
          condition_label_ 天气词
          range_label_ 合并行
        mini_avatar_ 右下 44x34
        hint 英文硬编码
        weather_particles_ 雨雪
      system_view_ 系统类
        card 18,16 284x176
        icon / title / message / code
        progress + progress_label
    共享覆盖层
      notification_label_ 底部 292
      toast_ 292x44
      low_battery_popup_ 208x66
    13 个 UiScene
      独立布局 6 个
        kBoot kNetwork kActivating
        kStandbyActive kStandbyAmbient kUpgrading
      复用 system_view_
        kError kAudioTesting
      复用 main_view_
        kConnecting kListening kThinking
        kSpeaking kNotifying
```

## 2. 场景状态机（与 `02-ui-spec.md` §4 一致，标注已实现路径）

```mermaid
stateDiagram-v2
    [*] --> Boot
    Boot --> Network: 启动网络
    Network --> Activating: 连接成功
    Activating --> StandbyActive: 激活完成
    StandbyActive --> StandbyAmbient: 60s 无交互（StandbyService）
    StandbyAmbient --> StandbyActive: 触摸/唤醒 ExitAmbient
    StandbyActive --> Connecting: ToggleChatState
    Connecting --> Listening
    Listening --> Thinking: 收到 STT
    Thinking --> Speaking: tts start
    Speaking --> Listening: 自动聆听
    Speaking --> StandbyActive: 手动模式
    StandbyActive --> Notifying: 服务端 notify
    StandbyActive --> Upgrading: OTA
    StandbyActive --> Error: 网络/Alert
    Error --> StandbyActive: 恢复
```

对应代码入口：`main/application.cc`（`SetScene` 调用点 ×18）、
`main/standby/standby_service.cc:83`（进入环境）、`:137`（退出环境）。

## 3. 交互矩阵（目标 vs 实现）

| 输入 | 场景 | 目标行为 | 实现状态 |
| --- | --- | --- | --- |
| 说「你好小智」 | 待机/环境 | 进 Listening | ✅ |
| BOOT 单击 | 待机/环境 | 开始对话 | ✅ |
| BOOT 单击 | Listening | 停止聆听 | ✅ |
| BOOT 单击 | Speaking | 打断 | ✅ |
| 触摸点按人物 | 待机 | 开始对话 + 手势反馈 | ✅ `AvatarClickEvent` |
| 触摸点按屏幕 | 环境 | 退出环境 | ✅ 走 `ExitAmbient` |
| 触摸点按天气卡 | 待机/环境 | 刷新天气，**30 s 冷却** | ✅ 冷却期内提示剩余秒数 |
| **状态栏下滑** | 任意 | **打开快捷面板，跟手** | ✅ `QuickPanel` |
| **面板内上滑** | 面板打开 | **收起面板，跟手** | ✅ 抓取条负责 |
| **面板点静音** | 面板打开 | **音量 0，记住原值** | ✅ 再点精确恢复 |
| **面板点夜灯** | 面板打开 | **亮度 20%，记住原值** | ✅ 再点精确恢复 |
| **面板拖亮度/音量** | 面板打开 | **实时调节并持久化** | ✅ 普通 LVGL 滑块 |
| 触摸点按 Toast | 任意 | 提前关闭 | ⚠️ 实际提示走 `notification_label_`，会按时自动消失 |
| 长按 BOOT 2 s | 任意 | 重新配网 | ❌ 未注册 `OnLongPress` |

## 4. 待修差距思维导图（按修复优先级）

> **全部 P0–P3 已于 2026-12-12 修复**，下方保留原始差距清单作为历史记录；
> 每项的实际修复见 `08-progress.md` §5 的 P0-A…P11。

```mermaid
mindmap
  root((待修差距))
    P0 阻塞可用性 已修
      字幕两行重叠
        user TOP_LEFT 与 assistant BOTTOM_LEFT
        同挤 66px 气泡内
        assistant 高 42 行高 28 只容 1.5 行
        截断字符显示不全
      环境模式时钟位置
        transform_scale 512 以左边缘为轴
        数字右移侵入天气卡
        16px 字体放大到 33px 非 48px
    P1 文案与规范 已修
      环境提示英文硬编码 cc:364
      提示无 10s 淡出
      环境日期格式 2026 / 12 / 12
      待机无问候语与中时钟
      环境无我在这儿气泡
      天气卡 116x104 而非 112x184
      高低湿度合并一行
    P2 交互缺口 已修
      天气卡无 30s 冷却
      Toast 不可点击
      无长按 BOOT
    P3 动效缺口 已修
      无 300ms 场景淡入
      无进入环境缩放动画
      眨眼为固定 3s 非 3-6s 随机
    P4 验收缺口 部分
      24h 长稳未做
      帧率/堆曲线未做
      构建矩阵 已完成
      触摸四角未验
```

## 5. 实机证据 ↔ 源码定位

> 下表是**修复前**的定位记录，保留作为「当初为什么这么改」的依据。
> 每一项现已在 `08-progress.md` §5 中标记为已修。

| 现象（实机可见） | 源码位置 | 根因 |
| --- | --- | --- |
| 说话时两行字幕叠在一起、下行被裁 | `rich_ui_display.cc` 原 `BuildMainView()` | 两个 label 同挤一个 66 px 气泡 → **已改为两个独立气泡** |
| 环境模式大时钟压在天气卡左边、比预告的小 | 原 `BuildAmbientView()` | `transform_scale(512)` → **已改为真 48 px 字体** |
| 环境模式底部提示是英文 | 原 `:364` | 硬编码英文 → **已改中文 + 10 s 淡出** |
| 环境模式天气卡偏小、信息挤成一行 | 原 `:309-337` | `116×104` 合并行 → **已改 `112×184` 三行** |
| 待机页只有「待命 / 你好，我是小智」 | 原 `:562` | 缺问候语/时钟/天气 chip → **已补全** |
| 待机/环境无 300 ms 淡入 | 原 `:529-541` | 硬切 → **已加 180 ms 淡入** |

## 6. 如何复现本文的截图

```powershell
# 1) 抓实机帧（写入 <repo>/tmp/captures/，不要用 %TEMP%）
./scripts/capture-snapshot.ps1 -Ip <device-ip> -Count 4 -Tag dialog

# 2) 挑选有代表性的帧放进文档证据目录
Copy-Item tmp\captures\dialog-*.jpg docs\rich-ui\mockups\actual\live-speaking-1.jpg

# 3) 重新生成三列对照图
python docs\rich-ui\mockups\render_actual.py
```

`render_actual.py` 里每个块的坐标都注明来源源码行；**改代码后必须同步改这里**，
否则对照图会变成第二份失真真相。

设备 IP 每次启动会变，先 `arp -a` 或扫描 8080 端口。

## 7. 按图开发的建议顺序

1. **先修 P0 两处**（字幕重叠、时钟缩放）：都是本文件 §5 里定位到行的小改动，
   改完可立即重新抓图比对第 2、3 列是否与第 1 列一致。
2. 再按 P1 把环境模式布局改成规范尺寸（天气卡 `112×184`、三行独立、气泡）。
3. P2/P3 交互与动效补齐后，再进入 `08-progress.md` §6 的 M4 验收。

每修完一项，回到本文件对照表勾掉对应行，并同步 `08-progress.md` §5。
