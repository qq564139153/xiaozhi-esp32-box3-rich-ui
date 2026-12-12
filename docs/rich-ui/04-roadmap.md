# 04 实施路线图与验收计划

- 目标：把「常驻桌面富 UI」拆成可独立验证的阶段，任何阶段中断都能保留可运行固件。
- 估算按 1 名熟悉 ESP-IDF/LVGL 的工程师计；不含实机采购/等待时间。

---

## 1. 阶段总览

| 阶段 | 名称 | 产出 | 估算 | 验收门槛 |
| --- | --- | --- | --- | --- |
| M0 | 文档基线 | 本目录 5 份文档 + 视觉草图 | 0.5 d | 需求/UI/技术方案评审通过 |
| M1 | UI 骨架 | 新 Display 类、4 个空场景、状态切换 | 1.5–2 d | 编译通过；实机场景切换待验证 |
| M2 | 待机 + 时间/天气 | 人物、StandbyActive、Ambient、SNTP、Open-Meteo | 2–3 d | 静置 60 s 切环境模式，时间/天气正确 |
| M3 | 对话场景 + 触摸 | Listening/Thinking/Speaking、字幕、触摸 | 2–3 d | 语音全链路 UI 正常，点按/打断有效 |
| M4 | 打磨 + 验证 | 动效、异常、字体、性能、文档 | 1.5–2 d | 24 h 冒烟、构建矩阵、烧录说明 |
| M5 | 发布 | Git 仓库、Release 说明、可选固件 | 0.5 d | 远程仓库可复现构建 |

总计约 **8–11 个工作日**。如果触摸批次不确定，M3 预留 0.5 d 缓冲。

> **进度事实以 [`08-progress.md`](08-progress.md) 为准**，本节表格只描述计划范围。
>
> **2026-12-12 更新**：M1–M3 的验收项已按实机结果勾选；M4 追加了「顶部状态栏 +
> 快捷控制面板 + 机器人形象重做」三项计划外工作，构建矩阵已全部验证。
> 勾选状态与 `08-progress.md` 冲突时以后者为准。

## 2. 里程碑细节

### M0 文档基线（已完成）

- [x] 需求规格 `01-requirements.md`
- [x] UI/交互规范 `02-ui-spec.md`
- [x] 技术设计 `03-technical-design.md`
- [x] 路线图 `04-roadmap.md`
- [x] 实现任务说明 `05-implementation-brief.md`
- [x] 场景视觉草图 `mockups/ui-scenes.png`
- [x] 用户确认（广州、GT911→TT21100 自动回退、手工合并上游、仓库名）
- [x] 记录上游 `PROJECT_VER=2.6.0`、`v2.6.0-55-gc2b74ab` 与完整 commit
- [x] 修复本机 ESP-IDF Python venv / host 编译环境（ESP-IDF v6.1.1）

**退出条件**：用户确认“按此实现”，或把文档交给实现方。

### M1 UI 骨架（源码与构建已完成，实机已验证）

工作项：

1. [x] `Display` 增加 `SetScene/SetTimeInfo/SetWeatherInfo/SetActivationInfo/SetUpgradeProgress/SetNetworkInfo`。
2. [x] 新增 `ui_types.h`、`ui_theme.h`。
3. [x] 新增 `RichUiDisplay`，重写 `SetupUI`、状态栏、主题、字幕和场景骨架。
4. [x] 板级条件实例化 `RichUiDisplay`。
5. [x] Kconfig/CMake 接入。
6. [x] 在 `Application::HandleStateChangedEvent` 注入场景切换。

验收：

- [x] `idf.py build` 通过（ESP-IDF v6.1.1，`zh-CN` + `wn9_nihaoxiaozhi_tts`）。
- [x] 关闭 `CONFIG_ESP_BOX3_RICH_UI` 后完整构建通过。
- [x] 串口无 LVGL 断言/空指针。
- [x] 启动显示 Boot；联网/激活/待机场景能切换。

### M2 待机 + 时间/天气

工作项：

1. `AvatarWidget` 基础版（头/眼/嘴/腮红/身体）+ 呼吸/眨眼。
2. StandbyActive 布局：问候、提示、时间、天气 chip。
3. Ambient 布局：大时钟、日期、天气卡、迷你人物、底部提示。
4. `StandbyService`：1 s 定时器、空闲超时、场景切换。
5. SNTP + 时区。
6. `WeatherClient` + Open-Meteo 解析 + WMO 映射。
7. 天气任务/重试/缓存/网络恢复；复用 `NetworkInterface::CreateHttp()`。
8. 天气图标矢量绘制。

验收：

- [x] 时间未同步显示 `--:--`，同步后正确。
- [x] 静置 60 s 切环境模式；触摸/按键/唤醒立即退出。
- [x] 天气成功显示温度/天气/最高最低/湿度；失败显示占位。
- [ ] 待机 10 分钟无看门狗；CPU 不长期 100%。（需 24 h 长稳一并测量）

### M3 对话场景 + 触摸

工作项：

1. Listening：脉冲环、用户 STT 气泡、声波。
2. Thinking：三点动效、保留用户文本。
3. Speaking：嘴型、声波、助手字幕（按句累积，协议不提供逐 token 文本）。
4. 服务端 `emotion` 映射人物表情。
5. Toast/Alert/错误/升级场景。
6. 触摸初始化（GT911 优先，TT21100 自动回退）+ 点击/防抖。
7. Application 注入 STT→Thinking、激活信息、网络事件。
8. 场景切换动画/资源释放。

验收：

- [x] 唤醒→聆听→思考→回答→待机全链路 UI 正确。
- [x] 字幕不溢出；打断立即停动画。
- [x] 点人物/屏幕可开始/停止/打断；环境模式天气卡只刷新并保持 Ambient。
      天气卡 30 s 冷却已于 2026-12-12 补齐（`08-progress.md` P2）。
- [x] 触摸失败时 BOOT/语音仍可用。

### M4 打磨 + 验证

工作项：

1. [x] 动效调参（呼吸/眨眼/脉冲/声波/粒子）。
2. [x] 夜间降亮度（改为快捷面板的「夜灯」开关，带亮度记忆）。
3. [x] 静态文案子集字体生成/覆盖检查，assets 加载后聊天字体更新。
      字体改为由 `scripts/gen-rich-ui-fonts.ps1` 从源码自动收集字形。
4. [x] 异常：断网、天气失败、激活失败、升级失败。
5. [ ] 24 h 长稳；内存/帧率记录。
6. [ ] README、构建/烧录/激活文档、已知限制。
7. [x] 构建矩阵：富 UI 开/关、天气开/关、触摸开/关。

**计划外追加（2026-12-12）**：

8. [x] 顶部状态栏常驻：Wi-Fi / 电量 / 音量 / 时钟 + 下拉手柄。
9. [x] 顶部下滑快捷控制面板：Overlay、跟手拖动、吸附、静音/夜灯/刷新/收起、亮度与音量滑块。
10. [x] 机器人形象重做：手脚、会摆动的小啾啾、眉毛表情、待机手势、点击反馈、Kconfig 自定义。
11. [x] 环境模式按规范重排：真 48 px 大时钟、`112×184` 天气卡、三行温湿度、「我在这儿」气泡、中文提示 10 s 淡出。
12. [x] 调试工具链：烧录取证脚本、手势注入端点、`/state` 状态端点（见 `11-debug-toolchain.md`）。
13. [x] 修复「哭脸嘴」：`SetSmileCurve` 抛物线符号反转，使笑弧中心下沉（见 `08-progress.md` §5.2）。
14. [x] 天气页头像升级：复用完整 `AvatarWidget`（小啾啾/身体/手脚/手势），与聊天页同一形象。
15. [x] 笑嘴改为 `lv_line` 连续曲线，三页/各场景共用同一 `SetSmileCurve()`，消除点阵感（见 §5.3）。
16. [x] 嘴巴按官方参考图重设计：裁剪盒+圆形的「碗形嘴+小舌头」，说话时开合（见 §5.4）。
17. [x] 修复「下拉面板有电池图标、状态栏没有」：两处电池槽统一为「创建即隐藏、只由有效读数点亮」，
    并把两格的真实隐藏标志暴露到 `/state`（见 `08-progress.md` §5.6）。
18. [x] 天气卡内容改 flex 纵向居中 + 图标收缩到墨迹（见 `08-progress.md` §5.5）。
19. [x] 底座电池经 GPIO10 分压读出并显示图标（纠正旧「读不到」结论，见 `08-progress.md` §5.6b）；
    [ ] 充电中/充满的走势判定与分压比校准待真实充放电验证。

验收：

- [ ] 24 h 无看门狗/花屏/内存泄漏（至少无持续下降）。
- [x] `idf.py size` app 余量 ≥ 10%（实测 31%）。
- [x] 构建矩阵 4 种组合通过。
- [ ] 文档可让新用户从零烧录并激活（根 `README.md` 仍是上游原版，见 DOC-01）。

### M5 发布

- 创建 GitHub 仓库 `xiaozhi-esp32-box3-rich-ui`（public，MIT，保留上游 LICENSE）。
- 提交分阶段：docs → skeleton → standby/weather → conversation/touch → polish.
- 打 tag `v0.1.0-box3-rich-ui`（可选）。
- Release notes：基线 commit、IDF 版本、已知限制、烧录命令。
- 可选：提供合并后的固件 bin（不强制，注意 assets 分区）。

## 3. 工作项拆分（可直接建 issue）

| ID | 标题 | 依赖 | 估时 |
| --- | --- | --- | --- |
| UI-01 | Display 场景接口 + ui_types | 无 | 0.5 d |
| UI-02 | RichUiDisplay 骨架/背景/状态栏 | UI-01 | 0.5 d |
| UI-03 | 场景切换/动画框架 | UI-02 | 0.5 d |
| UI-04 | AvatarWidget 基础 + 情绪 | UI-02 | 1 d |
| UI-05 | 待机/环境布局 | UI-04 | 1 d |
| UI-06 | Listening/Thinking/Speaking 布局 | UI-04 | 1.5 d |
| UI-07 | Toast/Alert/Error/Upgrade | UI-03 | 0.5 d |
| SVC-01 | StandbyService 定时/空闲 | UI-01 | 0.5 d |
| SVC-02 | SNTP/时区 | SVC-01 | 0.3 d |
| SVC-03 | WeatherClient/Open-Meteo | 无 | 1 d |
| SVC-04 | 天气任务/重试/缓存 | SVC-03 | 0.5 d |
| TOUCH-01 | GT911 + TT21100 自动探测 | 板级 | 0.5 d |
| TOUCH-02 | 点击/防抖/事件 | TOUCH-01 | 0.5 d |
| APP-01 | Application 状态/STT/激活/网络钩子 | UI-01 | 0.5 d |
| QA-01 | 构建矩阵/单测 | 全部 | 0.5 d |
| QA-02 | 24 h 长稳/性能 | 全部 | 1 d |
| DOC-01 | README/烧录/激活/限制 | 全部 | 0.5 d |

## 4. 测试矩阵

| 配置 | 目的 | 期望 | 状态（2026-12-12） |
| --- | --- | --- | --- |
| 富 UI=on，天气=on，触摸=on | 主路径 | 全功能 | ✅ 实机验收 |
| 富 UI=on，天气=off，触摸=on | 无天气降级 | 显示 `--`，语音正常 | ✅ 编译通过（曾因 `WEATHER_CITY` 依赖而失败，已修） |
| 富 UI=on，天气=on，触摸=off | 触摸失败降级 | BOOT/语音正常 | ✅ 编译通过 |
| 富 UI=off | 回归上游 | 默认 UI 正常 | ✅ 编译通过 |
| 无 assets 分区 | 字体降级 | 静态中文正常，聊天可能缺字 | ✅ 编译通过（`FLASH_NONE_ASSETS=y`，0x2B3720 / 余量 31%）；实机未验 |
| 断网/弱网 | 可靠性 | 不卡死；恢复行为按 `78/esp-wifi-connect` 实测 | ⏳ 未测 |
| 官方返回更高固件 | 人工同步保护 | 只更新配置/激活；不自动覆盖富 UI | ✅ 已实现保护开关，未做真机 OTA 演练 |

> 构建矩阵的 4 种组合由 `idf.py reconfigure` + `idf.py build` 逐一验证；
> 改 Kconfig 后必须 reconfigure，否则 `build/config/sdkconfig.h` 不会更新。

## 5. 验收清单（Definition of Done）

### 功能

- [x] 首次烧录可配网/激活/绑定 `xiaozhi.me`。
- [x] 待机人物可见，呼吸/眨眼正常运行（另含手势与点击反馈）。
- [x] 60 s 无交互进入环境模式，时间/日期/天气正确。
- [x] 唤醒→聆听→思考→回答→待机全链路场景正确。
- [x] 回答字幕按完整句子累积，打断立即停止；用户/助手气泡分离，不重叠不裁切。
- [x] 通知/错误/升级有可读界面。
- [x] 触摸点按/天气刷新/防抖有效；失败降级。
- [x] 关闭富 UI 可回退默认 UI。
- [x] 官方 OTA 配置、服务器时间和激活可用，默认不自动安装官方固件。
- [x] `UPSTREAM.md` 与 `PROJECT_VER`、Git describe、完整 commit 一致。
- [x] 顶部状态栏常驻 Wi-Fi/音量/时钟；电量图标仅在 `Board::GetBatteryLevel()` 返回 true 时出现
      （BOX-3 基础板无电量检测，故常态隐藏，见 `08-progress.md` §5.6）。
- [x] 顶部下滑快捷面板可开合、滑块可调、夜灯记忆亮度。

### 质量

- [x] `idf.py build` 通过（IDF 6.1）。
- [x] 4 种构建组合通过。
- [ ] 24 h 冒烟无看门狗/花屏/崩溃。
- [x] app 分区余量 ≥ 10%（实测 31%）。
- [x] 无 `sdkconfig`/`build/`/密钥入库。
- [ ] 文档包含 IDF 版本、构建/烧录/激活/已知限制（根 README 待改写）。

### 交付

- [x] Git 提交分阶段、信息清晰。
- [ ] 远程仓库可克隆并复现构建（`main` 已与 `origin/main` 一致，但未做「全新克隆后重新构建」的验证）。
- [ ] README 首屏说明“这是什么/怎么烧/怎么激活”。
- [x] 保留上游 LICENSE 与版权声明。

## 6. 风险缓冲

| 风险 | 缓冲 |
| --- | --- |
| 触摸批次/坐标不对 | +0.5 d（GT911 优先，TT21100 自动回退） |
| 中文字体/动态字形问题 | +0.5 d（仓库子集字体 + assets 双路径） |
| LVGL 性能不达标 | +0.5 d（减粒子/降帧/静态化） |
| IDF 6.1 组件兼容 | +1 d（必要时回退 6.0.2，记录差异） |
| 官方服务激活问题 | 不占开发时间，文档标注“以官方页面为准” |
