# 09 UI 交互思维导图（目标 / 实机 / 差距）

> 本文件是**导航层**：把 `02-ui-spec.md`（目标）与 HEAD 实际实现（代码 + 实机）
> 放在同一张图上，便于按图开发。规范细节仍以 `02-ui-spec.md` 为准，进度以
> `08-progress.md` 为准；本文件只负责「哪里对不上、下一步改哪一处」。

## 0. 三份可视化产物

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
| 触摸点按人物/屏幕 | 待机 | 开始对话 | ✅ `GeneralClickEvent` |
| 触摸点按屏幕 | 环境 | 退出环境 | ✅ 走 `ExitAmbient` |
| 触摸点按天气卡 | 待机/环境 | 刷新天气，**30 s 冷却** | ⚠️ 能刷新，**无冷却**（P2） |
| 触摸点按 Toast | 任意 | 提前关闭 | ❌ `toast_` 已 `remove_flag(CLICKABLE)` |
| 长按 BOOT 2 s | 任意 | 重新配网 | ❌ 未注册 `OnLongPress` |
| 触摸滑动 | 首版 | 不支持 | — |

> 注意 `toast_` 在 `rich_ui_display.cc:431` 被显式移除可点击标志，与规范 §8
> 「点击 Toast 提前关闭」冲突；实际提示走的是 `notification_label_`，也不可点。

## 4. 待修差距思维导图（按修复优先级）

```mermaid
mindmap
  root((待修差距))
    P0 阻塞可用性
      字幕两行重叠
        user TOP_LEFT 与 assistant BOTTOM_LEFT
        同挤 66px 气泡内
        assistant 高 42 行高 28 只容 1.5 行
        截断字符显示不全
      环境模式时钟位置
        transform_scale 512 以左边缘为轴
        数字右移侵入天气卡
        16px 字体放大到 33px 非 48px
    P1 文案与规范
      环境提示英文硬编码 cc:364
      提示无 10s 淡出
      环境日期格式 2026 / 12 / 12
      待机无问候语与中时钟
      环境无我在这儿气泡
      天气卡 116x104 而非 112x184
      高低湿度合并一行
    P2 交互缺口
      天气卡无 30s 冷却
      Toast 不可点击
      无长按 BOOT
    P3 动效缺口
      无 300ms 场景淡入
      无进入环境缩放动画
      眨眼为固定 3s 非 3-6s 随机
    P4 验收缺口
      24h 长稳未做
      帧率/堆曲线未做
      天气关闭/触摸关闭未构建
      触摸四角未验
```

## 5. 实机证据 ↔ 源码定位

| 现象（实机可见） | 源码位置 | 根因 |
| --- | --- | --- |
| 说话时两行字幕叠在一起、下行被裁 | `rich_ui_display.cc:257-274` | `user_text_label_` 对齐 `TOP_LEFT(0,0)`，`assistant_text_label_` 对齐 `BOTTOM_LEFT(0,0)` 且固定高 42；气泡内高 66−12(pad)=54。用户文本第 1 行占 0..28，助手文本占 54−42=12..54 → **重叠 12..28 区间**。20 px 字体 `.line_height = 28`，42 高只容 1.5 行，第 2 行被裁。 |
| 环境模式大时钟压在天气卡左边、比预告的小 | `rich_ui_display.cc:287-294` | 用 `transform_scale(512)` 放大 16 px 字体而非使用 48 px 字体；LVGL 缩放以对象左上为轴，文字因此右移。 |
| 环境模式底部提示是英文 | `rich_ui_display.cc:364` | 硬编码 `"Tap weather to refresh"`，且无 10 s 淡出。 |
| 环境模式天气卡偏小、信息挤成一行 | `rich_ui_display.cc:309-337` | 卡片 `116×104`，`ambient_range_label_` 把最低/最高/湿度合并成 `13/22 71%`。 |
| 待机页只有「待命 / 你好，我是小智」 | `rich_ui_display.cc:562` | `SetSceneTitle` 只给标题+详情+底部提示，规范 §5.4 的问候语、中时钟、日期、天气 chip 未建。 |
| 待机/环境无 300 ms 淡入 | `rich_ui_display.cc:529-541` | 场景切换只用 `add_flag/remove_flag(HIDDEN)` 硬切。 |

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
