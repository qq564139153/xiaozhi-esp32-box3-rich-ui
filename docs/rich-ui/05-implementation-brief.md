# 05 Implementation Brief（交给 Codex / 实现方）

> 这份文件是给实现方的任务说明。先读 `01-requirements.md`、`02-ui-spec.md`、`03-technical-design.md`，再动代码。
> 目标不是“做一个 demo”，而是能烧录到 ESP32-S3-BOX-3、接入小智官方免费服务、长期待机的可复现工程。

## 1. 任务

在本仓库（`78/xiaozhi-esp32` fork，基线 `c2b74ab904fb51523f62ff3268f2f90f8482bc72`）中实现：

1. 一套 ESP32-S3-BOX-3 专用的 LVGL 富 UI（场景化、人物、时间/天气、对话字幕、动效）。
2. 常驻待机：有人/近期交互时人物待机；60 s 无交互切大时钟+天气环境模式。
3. 保留小智官方免费服务：默认 OTA、激活流程、Qwen 实时语音；不改协议、不自建服务器。
4. 基础触摸交互：点按开始/停止/打断、点天气卡刷新。
5. 文档、Kconfig、构建/烧录/激活说明、验收记录。

## 2. 先读什么

按顺序：

1. `docs/rich-ui/01-requirements.md` —— 做什么、不做什么、验收标准。
2. `docs/rich-ui/02-ui-spec.md` —— 每个场景的坐标、颜色、字体、动效、文案。
3. `docs/rich-ui/03-technical-design.md` —— 架构、文件、API、线程、Kconfig、构建。
4. `docs/rich-ui/04-roadmap.md` —— 分阶段、工作项、测试矩阵。
5. 上游 `AGENTS.md` / `docs/custom-board.md` / `docs/code_style.md`。

## 3. 默认决策（无需再问）

| 问题 | 默认 |
| --- | --- |
| UI 语言 | 中文优先；静态中文用内置 CJK 字体 |
| 城市 | 北京（`39.9042,116.4074`），menuconfig 可改 |
| 人物风格 | 圆头小机器人「小智」，LVGL 矢量绘制，不用图片 |
| 触摸 | 首版做 GT911（公开资料/常见 BSP 的主路径）；TT21100 作为可选兼容，实测确认后再启用；失败降级 |
| 夜间降亮度 | 默认关闭（`CONFIG_RICH_UI_NIGHT_DIM=n`） |
| 雨雪粒子 | 默认开启（`CONFIG_RICH_UI_RAIN_SNOW_FX=y`），仅环境模式 |
| 免费服务 | 不改 OTA URL；文档写清 `xiaozhi.me` 激活 |
| 显示风格 | 必须是 `USE_DEFAULT_MESSAGE_STYLE`；WeChat/Emote 风格不与富 UI 组合 |
| 仓库 | 新建独立仓库，public，MIT，保留上游 LICENSE |
| 主题 | 富 UI 固定深色视觉；不跟随 light/dark 切换背景 |
| 唤醒词 | 不改，沿用上游“你好小智” |

## 4. 硬约束

- **不要改** `main/protocols/*` 的协议语义；不要改音频链路、唤醒词模型、OTA 签名。
- **不要** 直接调用 `LcdDisplay::SetTheme()`；富 UI 必须重写 `SetTheme`，否则默认控件空指针。
- **不要** 用 `kDeviceStateFatalError` 作为错误场景唯一入口；该状态当前没有代码进入。错误走 `MAIN_EVENT_ERROR`/`Alert()`，并注意 Idle 处理里的 `last_error_message_` 守卫。
- **不要** 重写 `UpdateStatusBar` 后丢掉电池/低电量逻辑；必须从 `Board::GetBatteryLevel` 重新实现。
- **不要** 在 `Application` 主循环/音频任务里做 HTTP、文件 IO、长延时。
- **不要** 在 LVGL 锁外操作任何 `lv_*` 对象。
- **不要** 提交 `sdkconfig`、`build/`、`managed_components/`、个人 Wi-Fi/激活码/Token。
- **不要** 把大图/GIF 作为首版依赖；人物/天气图标全部矢量绘制。
- 遵循仓库 `.clang-format`；只格式化改动文件。
- 关闭 `CONFIG_ESP_BOX3_RICH_UI` 时，必须还能编译并运行上游默认 UI。
- `CONFIG_ESP_BOX3_RICH_UI` 必须 `depends on BOARD_TYPE_ESP32_S3_BOX_3 && USE_DEFAULT_MESSAGE_STYLE`；不要在 WeChat/Emote 风格下静默替换。
- 不要改其他板卡的引脚；新增逻辑必须 `depends on BOARD_TYPE_ESP32_S3_BOX_3`。
- 运行环境版本：ESP-IDF 6.1、LVGL 9.5、`esp_lvgl_port` 2.9；如果实际依赖版本不同，以 `main/idf_component.yml` 为准并记录。

## 5. 实施顺序（必须按阶段可编译）

### Step 1：接口与骨架

- 新增 `main/display/ui_types.h`。
- `main/display/display.h` 增加 6 个虚函数空实现：`SetScene`、`SetTimeInfo`、`SetWeatherInfo`、`SetActivationInfo`、`SetUpgradeProgress`、`SetNetworkInfo`。
- 新增 `main/display/rich_ui/rich_ui_display.h/.cc`，继承 `SpiLcdDisplay`。
- 先只实现：`SetupUI` 画背景/状态栏/空 view；`SetScene` 在 Boot/Standby/System 间切换。
- 板级条件实例化；Kconfig/CMake 接入。
- 编译、烧录、确认不白屏、不崩溃。

### Step 2：人物与待机

- `AvatarWidget`：头/面罩/眼/嘴/腮红/天线/身体；呼吸 + 眨眼 + 情绪。
- StandbyActive 布局（坐标见 UI 规范）。
- Ambient 布局（大时钟、日期、天气卡、迷你人物）。
- 暂用假数据（固定时间/天气）验证布局。

### Step 3：时间/天气服务

- `StandbyService`：1 s 定时器、空闲超时、场景切换。
- SNTP + `CST-8`。
- `WeatherClient`：Open-Meteo HTTPS、cJSON、WMO 映射。
- 天气任务/重试/网络恢复。
- 真数据替换假数据。

### Step 4：对话场景

- Listening/Thinking/Speaking 布局、脉冲环、三点、嘴型、声波、字幕。
- Application 注入：Starting/Boot、Idle/Standby、Connecting、Listening、Speaking、Notifying、AudioTesting、Upgrading；STT→Thinking；TTS→Speaking；激活信息；错误由 `Alert()`/`MAIN_EVENT_ERROR` 驱动（不要只依赖 FatalError）。
- 情绪映射。

### Step 5：触摸与异常

- GT911 初始化（P0）；TT21100 作为可选兼容，实测确认后再启用；LVGL indev、点按/防抖。
- Toast/Alert/Error/Upgrade；升级进度走新增 `SetUpgradeProgress`，连接 SSID 走 `SetNetworkInfo`。
- 重写状态栏时必须重新实现电池/充电/低电量逻辑（`Board::GetBatteryLevel`）。
- 断网/天气失败/激活失败；验证 `78/esp-wifi-connect` 是否自动重连，不可靠则补重试。
- 字幕按句累积（协议每次发送完整句子，`SetChatMessage` 替换）。
- 若保留“长按 BOOT 2 s 重新配网”文案，必须新增 `boot_button_.OnLongPress`；否则删除该文案。

### Step 6：打磨与验证

- 动效调参、性能、24 h 冒烟、构建矩阵。
- README/烧录/激活/已知限制。
- Git 提交、推送远程。

## 6. 关键文件清单

新增：

```
main/display/ui_types.h
main/display/rich_ui/ui_theme.h
main/display/rich_ui/avatar.h
main/display/rich_ui/avatar.cc
main/display/rich_ui/weather_icon.h
main/display/rich_ui/weather_icon.cc
main/display/rich_ui/rich_ui_display.h
main/display/rich_ui/rich_ui_display.cc
main/standby/weather_client.h
main/standby/weather_client.cc
main/standby/standby_service.h
main/standby/standby_service.cc
```

修改：

```
main/display/display.h
main/application.cc
main/application.h（如需声明）
main/boards/espressif/esp32-s3-box-3/esp_box3_board.cc
main/boards/espressif/esp32-s3-box-3/config.h
main/boards/espressif/esp32-s3-box-3/README.md
main/Kconfig.projbuild
main/CMakeLists.txt
main/idf_component.yml（TT21100，可选）
sdkconfig.defaults（LVGL 字体）
```

## 7. 构建与验证命令

```bash
# 环境（Linux/macOS）
. $IDF_PATH/export.sh
idf.py --version   # 6.1.x

# 目标与配置
idf.py set-target esp32s3
idf.py menuconfig
# Xiaozhi Assistant -> Target Board -> Espressif ESP32-S3-BOX-3
# Xiaozhi Assistant -> Select display style -> Enable default message style
# Xiaozhi Assistant -> ESP32-S3-BOX-3 rich UI -> 配置城市/超时

# 构建
idf.py build

# 或走仓库脚本（注意 board 路径）
python3 scripts/build.py espressif/esp32-s3-box-3 --name esp-box-3

# 烧录（首次包含 assets）
idf.py -p /dev/ttyACM0 flash monitor
```

Windows：

```powershell
C:\esp\esp-idf\export.ps1
idf.py set-target esp32s3
idf.py build
idf.py -p COM5 flash monitor
```

构建矩阵：

```bash
# 主路径
idf.py -DCONFIG_ESP_BOX3_RICH_UI=y build
# 关闭富 UI（回退上游）
# menuconfig 关闭后 build
# 关闭天气/触摸分别 build
```

## 8. 验收（必须写进最终报告）

1. `idf.py build` 通过；记录 IDF 版本、目标、Flash 大小、app 分区占用。
2. 实机烧录：配网 → 激活 → 待机 → 60 s 环境模式 → 唤醒 → 聆听 → 思考 → 回答 → 待机。
3. 触摸：点人物开始对话、点屏幕停止、点天气卡刷新；失败降级。
4. 断网/天气失败/时间未同步的兜底界面。
5. 24 h 冒烟结果（或至少 2 h，说明未完成项）。
6. 构建矩阵结果（富 UI 开/关、天气开/关、触摸开/关）。
7. 已知限制（触摸批次、免费服务政策、字体、性能）。
8. Git 提交记录 + 远程仓库地址。

报告模板：

```
## Build
- IDF: 6.1.x
- Target: esp32s3
- App size: ... / partition ...
- Assets: ...

## Tested
- [x] boot / wifi / activation
- [x] standby 60s -> ambient
- [x] wake -> listening -> thinking -> speaking -> idle
- [x] touch tap / weather refresh
- [x] offline / weather failure
- [ ] 24h soak (not completed, ran 2h)

## Known issues
- ...

## Commits
- ...
```

## 9. Git 要求

- 新仓库从本 fork 推送；保留上游历史/ LICENSE。
- 提交拆分建议：
  1. `docs: add rich UI requirements and design`
  2. `feat(display): add scene-based rich UI skeleton`
  3. `feat(standby): add clock, ambient mode and weather`
  4. `feat(ui): add avatar, conversation scenes and touch`
  5. `docs: add build, flash and activation guide`
  6. `chore: polish and validation`
- 不要提交 `sdkconfig`、`build/`、`managed_components/`、`releases/`。
- 提交前 `git status` 检查；不要 `git add -A` 把无关文件带进来。

## 10. 何时可以问人

只有以下情况需要暂停并询问：

- 实机触摸控制器既不是 GT911 也不是 TT21100（或 GT911 探测到但坐标完全对不上）；
- ESP-IDF 6.1 在当前环境无法安装/构建，且 6.0.2 也不行；
- 官方 `xiaozhi.me` 激活流程与文档描述不一致（截图/日志）；
- 实测 320×240 下动画无法达到 20 FPS，需要砍功能；
- 需要修改协议/服务端才能继续（本任务不应发生）。

其余按本文档默认决策实现，不要为了“更完整”扩大范围。
