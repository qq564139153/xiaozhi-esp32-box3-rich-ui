# 08 项目进度台账

最后审计：2026-12-12 11:10（Asia/Shanghai）

- 审计对象：`HEAD = 2e7bfe6`（审计基线 `54e10fa`），工作树干净，6 个 fork 独占提交
- 审计方式：git 边界 → 里程碑表 → 固件二进制反证 → 串口/截图实机取证 → 逐条对齐
- 结论：**M0–M3 完成且实机可用；M4 约 60%；M5 未开始**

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
| 跨项目通用方法（如「用 AppDescr 偏移 `0x30`/`0x70` 读版本」） | AI 知识库技能 |

更新本文件时，**不要**同时往技能库里抄一份状态表——那会立刻产生两个真相。

---

## 1. 里程碑总状态

| 阶段 | 状态 | 关键事实 |
| --- | --- | --- |
| M0 文档基线 | ✅ 完成 | `docs/rich-ui/` 10 份文档 + mockups |
| M1 UI 骨架 | ✅ 完成 | `RichUiDisplay` 继承 `SpiLcdDisplay`，13 个 `UiScene` |
| M2 待机 + 时间/天气 | ✅ 实机通过 | SNTP `CST-8`、Open-Meteo、静置 60 s 进环境模式 |
| M3 对话场景 + 触摸 | ✅ 基本完成 | GT911 三级探测成功；四角坐标方向未验收 |
| M4 打磨 + 验证 | ⚠️ 约 60% | 字体/OTA 防覆盖/截图服务完成；24 h 长稳、帧率、4 组合矩阵未做 |
| M5 发布 | ❌ 未开始 | 无 tag、无 release、根 `README.md` 仍是上游原版 |

---

## 2. 固件与源码的一致性（已验证）

曾怀疑「改了源码但没重新烧录」，因为 `build/xiaozhi.bin` 的 mtime 是 01:46，
而 `rich_ui_font_16.c` 与 `snapshot_server.cc` 的 mtime 是 10:21。用四招交叉验证，
**结论：设备上运行的固件就是当前 HEAD 的代码。**

| 验证手段 | 结果 |
| --- | --- |
| 新版字体字形字节串在 `xiaozhi.bin` 中检索 | **命中** |
| 旧版字体（commit `7865430` 的 160789 字节版）同法检索 | 不命中 |
| `xiaozhi_flashed.bin` 与 `xiaozhi.bin` 逐字节 diff | 仅 65 字节不同，集中在 `0xB0-0xCF`（ELF SHA256 字段）与尾部哈希 |
| 两者 AppDescr（`0x30` 版本 / `0x70` 时间） | 均为 `2.6.0` / `01:35:10 Dec 12 2026`，同一次构建 |
| 重新执行 `idf.py build` | 通过，`0x2a6b60`，app 分区余量 33%，与设备同尺寸 |

字节差异属于重链接的非确定性，不代表代码不同。

---

## 3. 实机证据

串口（COM4，RTS 复位后抓取）：

```text
I (418) EspBox3Board: Detected GT911 touch at 0x14
I (458) RichUiDisplay: LVGL touch input registered
I (2278) Application: Network connected
I (2278) StandbyService: SNTP started with timezone CST-8
I (2278) SnapshotServer: Snapshot endpoint: http://<device-ip>:8080/snapshot.jpg
I (3528) Application: Activation done
I (3658) AFE Pipeline: ... |WakeNet(wn9_nihaoxiaozhi_tts,)| ...
I (7678) WeatherClient: Weather updated: 19.0 C, code=51, humidity=70%
```

局域网截图（`http://192.168.31.59:8080/snapshot.jpg`，设备 IP 会变）：

- 待机场景正常：人物 + 「待命」+「你好，我是小智」+「按 BOOT 或说「你好小智」」。
- 静置 60 s 后进入环境模式：`10:35` / `2026 / 12 / 12` / 广州 /
  `19°C 毛毛雨 13/22 71%`，并显示雨粒子。
- 停放超过 6 分钟仍停在环境模式，未崩溃、未重启，`free sram` 稳定在约 128 KB。

---

## 4. 已完成工作项

- `Display` 场景接口；`ui_types.h`、`ui_theme.h`。
- `RichUiDisplay`：状态栏（电量/静音/网络）、主题、字幕、Toast、低电量弹窗。
- `AvatarWidget`：呼吸、眨眼、嘴型、情绪映射。
- `WeatherIconWidget`：矢量天气图标。
- `StandbyService`：1 s 定时器、空闲超时、SNTP、夜间降亮度（默认关闭）。
- `WeatherClient`：Open-Meteo + cJSON + WMO 映射 + 失败 60 s 重试。
- Listening / Thinking / Speaking 动效、三句字幕累积。
- GT911（`0x14` / `0x5D`）优先、TT21100（`0x24`）回退的三级探测 + LVGL 触摸注册。
- 16 px Noto CJK 静态子集（`--no-compress --no-prefilter`，255 字形）。
- 官方固件自动覆盖保护（`CONFIG_RICH_UI_MANUAL_UPSTREAM_SYNC=y`），激活/配置同步保留。
- 局域网只读截图端点（仅富 UI 构建启用）。
- 富 UI 开 / 关两种构建均通过。

---

## 5. 待修问题（按可交付性排序）

### P0-A 说话/聆听时用户与助手字幕重叠，且下行被裁（实机复现）

`main/display/rich_ui/rich_ui_display.cc:256-274`。

- `subtitle_box_` 为 `300×66`，`pad_all=6`，可用内高 `54`。
- `user_text_label_` 对齐 `LV_ALIGN_TOP_LEFT(0,0)`，占 `0..28`（20 px 字体 `.line_height=28`）。
- `assistant_text_label_` 对齐 `LV_ALIGN_BOTTOM_LEFT(0,0)` 且**固定高 `42`**，占 `54-42=12..54`。
- 两者在 `12..28` 区间**重叠**；助手文本高 42 只容 1.5 行，第 2 行被裁。
- 实机表现：字幕互相压字、底部一行只露出上半截。证据见 `09-ui-interaction-map.md` §5 与
  `mockups/actual/live-speaking-*.jpg`。

### P0-B 环境模式大时钟位置错误、字号不符

`rich_ui_display.cc:287-294`。

- 使用 `lv_obj_set_style_transform_scale(..., 512)` 放大 16 px 字体，而非规范要求的 48 px
  Montserrat；LVGL 缩放以对象左上为轴，导致数字整体右移侵入天气卡。
- 实机实测：数字高约 33 px（16×2），中心 x≈192；规范要求 `x=16,y=38`、48 px、无 transform。

### P1 环境模式底部提示文案错误

`main/display/rich_ui/rich_ui_display.cc:364` 硬编码英文 `"Tap weather to refresh"`。

- `02-ui-spec.md` §5.5 要求中文提示（“轻触屏幕 或 说「你好小智」”），且要求 10 s 后淡出。
- 当前**既不是中文，也没有淡出实现**。实机截图可直接看到该英文串。

### P2 天气卡点击缺少冷却

`rich_ui_display.cc:689` `WeatherCardClickEvent` 直接触发 `RefreshWeatherNow()`，
`02-ui-spec.md` §5.4/§5.5 要求 30 s 冷却，当前无防抖，连点会连续发起 Open-Meteo 请求。

### P3 环境模式布局偏离规范

| 项 | 规范（§5.5） | 实测 |
| --- | --- | --- |
| 天气卡尺寸 | `112×184` | `116×104` |
| 最高/最低/湿度 | 三行独立 | 合并为 `13/22 71%` |
| 迷你人物 | `x=18,y=146`，约 72×77 | 右下角 44×34 小面板 |
| 「我在这儿」气泡 | 有 | 无 |
| 进入动画 | 300 ms 淡入 | 无 |
| 日期格式 | “12月11日 周四” | `2026 / 12 / 12` |

### P4 M4 验收缺口

- 构建矩阵只验证「富 UI 开 / 关」，**天气关闭、触摸关闭两种组合未验证**。
- 24 h 长稳、堆内存曲线、刷新帧率、自动重连均未做。
- 触摸四角与中心坐标方向未人工确认（GT911 是否需要额外镜像未知）。
- DOC-01 未做：根 `README.md` 仍是上游原版，缺少 fork 的构建/烧录/激活说明。

### P5 文档内部不一致

`04-roadmap.md` 的 M2、M3 验收勾选仍为空，与 `06-acceptance.md` 及实机结果矛盾。

---

## 6. 建议下一步

1. 修 P0-A + P0-B（两处 `file:line` 级小改动，可直接观察效果）。
2. 修 P1 + P2（文案与冷却，小改动可立即烧录复验）。
3. 修 P3 布局，按 `02-ui-spec.md` §5.5 对齐。
4. 补 M4 构建矩阵两种组合 + 24 h 长稳记录。
5. 做 M5：根 `README.md` 改写 + 打 tag。

> 每一步修完，回到 [`09-ui-interaction-map.md`](09-ui-interaction-map.md) 更新对照表，
> 并重新跑 `python docs/rich-ui/mockups/render_actual.py` 让对照图与源码同步。

---

## 7. 环境备注（不要误判为回归）

- 必须先 `. C:\esp\esp-idf\export.ps1` 并设置 `PYTHONUTF8=1`，否则 `idf.py` 直接抛
  `TypeError: expected string or bytes-like object, got 'NoneType'`（`ESP_IDF_VERSION` 未设）。
- Host 测试 `python -m unittest discover -s scripts/tests`：`Ran 185 tests,
  FAILED (errors=12, skipped=62)`。12 个错误全部位于 `test_build` /
  `test_ci_selection` / `test_ogg_demuxer`，原因是 Windows 临时目录被占用、
  缺少 host C/C++ 工具链、系统 Git 不支持 `git init -b`。**与本项目的显示/待机
  模块无关，不构成固件回归。**
- 设备 IP 会变化，先 `arp -a` 或扫描 8080 端口再抓图。
