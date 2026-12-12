# 07 改造会话回顾：成功、失败与可复用经验

记录日期：2026-12-12

## 1. 会话目标

把 ESP32-S3-BOX-3 的原生小智固件改造成常驻桌面 AI 助手：

- 保留官方语音、协议、AEC、激活、OTA 配置与免费服务；
- 增加待机人物、环境时钟/天气、聆听/思考/回答、通知和错误场景；
- 支持 BOX-3 触摸；
- 保持可编译、可烧录、可回退和可长期同步上游。

## 2. 最终交付

- 上游基线固定为 `c2b74ab904fb51523f62ff3268f2f90f8482bc72`，
  `PROJECT_VER=2.6.0`，台账在 `UPSTREAM.md`。
- `RichUiDisplay` 继承 `SpiLcdDisplay`，协议和音频链路未改。
- M2 待机、时间、广州天气和环境模式完成。
- M3 对话场景、三句字幕、触摸、人物与语音动效完成。
- M4 静态 16 px CJK 子集、富 UI 开关矩阵、OTA 防覆盖和实机截图入口完成。
- 最新富 UI 固件约 `0x2A6B60`，应用分区保留约 33%。
- 代码提交并推送到 `origin/main`。

## 3. 成功经验

### 3.1 先固定基线和不可变约束

先记录完整 upstream commit、`PROJECT_VER` 和 `git describe`，再开始修改，
避免只记录 `2.6.0` 后无法确认真实上游位置。

明确“保留协议/音频/激活/免费服务，只换显示”后，代码边界集中在：

- `main/display/rich_ui/`
- `main/standby/`
- BOX-3 board
- `Application` 和 Kconfig/CMake 的窄钩子

### 3.2 分阶段保持可构建、可烧录

M1 到 M4 每阶段至少完成一次正式 BOX-3 构建。开发中使用：

```text
ESP-IDF v6.1.1
python scripts/build.py espressif/esp32-s3-box-3 --name esp-box-3 \
  --language zh-CN --wake-word nihaoxiaozhi
```

富 UI 关闭路径另用临时 board config overlay 构建，验证关闭
`CONFIG_ESP_BOX3_RICH_UI` 后仍走上游默认 UI。

### 3.3 用实机日志闭环关键行为

串口日志确认了：

- GT911 地址会在 `0x14` / `0x5D` 间出现，两个地址都必须支持；
- LVGL 触摸注册成功；
- 官方 OTA/MQTT、激活、唤醒词、语音对话和 Open-Meteo 正常；
- 空闲 60 秒确实进入 Ambient；
- 环境模式单击会重置空闲计时，并再次进入 Ambient；
- 天气卡点击会重新请求 Open-Meteo。

### 3.4 本地截图网关显著提高排障效率

新增只读接口：

```text
http://<device-ip>:8080/snapshot.jpg
```

直接复用 `Display::SnapshotToJpeg()`，同一局域网即可抓取实机画面，不再依赖
手机拍照或聊天软件转发。截图能发现串口日志无法暴露的文字、布局和颜色问题。

### 3.5 用官方字体链路生成静态子集

静态中文使用 Noto Sans CJK SC 16 px、4 bpp，并只打包 ASCII + rich UI 和
zh-CN 静态字符。聊天与服务端动态文本仍使用 assets 主题字体。

## 4. 失败经验与根因

### 4.1 状态文字重复

现象：聆听时“聆听中...”在顶部状态栏、场景标题和详情各出现一次。

根因：

- 三个 UI 区域都读取状态；
- 基类通知定时器结束时会无条件恢复 `status_label_`。

修复：

- 对话紧凑场景隐藏顶部状态；
- 标题和详情使用不同语义：“聆听中... / 请说话”；
- toast 结束由已有富 UI 定时器恢复，且只在非紧凑场景显示状态栏。

### 4.2 官方 OTA 防覆盖配置没有真正生效

现象：Kconfig 已存在 manual-sync 选项，但 `Application::CheckNewVersion()` 仍会
自动安装官方新固件。

修复：在自动升级入口增加 rich-UI/manual-sync 条件；保留检查、日志、激活和官方
配置同步，只禁止自动写入固件。

### 4.3 静态字体在实机上完全不显示

现象：人物和声波可见，但所有使用静态子集的文字为空。

根因：第一次用 `lv_font_conv` 默认压缩格式生成；本项目字体链路使用：

```text
--no-compress --no-prefilter --force-fast-kern-format
```

默认压缩字形在该板 LVGL 9.5 运行时没有正确渲染。重新按官方链路生成后文字恢复。

结论：验证字体不能只看编译成功，必须实机截图或屏幕确认。

### 4.4 截图服务早于 LWIP 启动，导致重启闪屏

现象：新固件上电后屏幕持续闪烁。

日志：

```text
assert failed: tcpip_send_msg_wait_sem
Invalid mbox
httpd_start
SnapshotServer::Start
```

根因：在 `Application::Initialize()` 阶段创建 HTTP server，此时 LWIP 尚未初始化。

修复：移到 `HandleNetworkConnectedEvent()`，网络连接后再启动。

结论：任何 socket/HTTP 服务不能在网络协议栈就绪前启动。

### 4.5 本地截图颜色错误

现象：文字和背景出现错误颜色、横向条带和色边。

根因：LVGL 9.5 已输出正确的 `LV_COLOR_FORMAT_RGB565`，旧代码又手工
`bswap16`，随后 JPEG 转换器按 little-endian RGB565 读取，导致通道错乱。

修复：移除重复字节交换。截图颜色随后与真实屏幕一致。

### 4.6 触摸点击测试存在噪声

现象：测试天气卡后短时间内出现额外 connecting/listening 循环。

处理：日志和后续 60 秒计时可区分“卡片刷新”和“额外点击”。物理验收应一次只做
一个动作，并等待对应日志，避免连续触摸污染结论。

### 4.7 Windows host 测试不是全绿

host unittest 出现临时目录被占用、缺少 host C/C++ 工具链及系统 Git 不支持
`git init -b` 的环境错误。不能把这些误判成固件回归；最终以富 UI 开/关两条
ESP-IDF 构建和 BOX-3 实机日志为准，同时保留环境限制说明。

## 5. 可复用检查表

1. 修改前确认 `upstream`、commit、`PROJECT_VER`、board variant 和 SDK。
2. UI 文本问题先检查实际场景层级、状态来源和通知恢复逻辑。
3. LVGL 字体生成必须复用仓库字体链路参数，并做实机画面验证。
4. 网络 socket/HTTP 服务只在网络连接事件后初始化。
5. RGB565 快照不要凭经验交换字节，先确认格式和编码器端序。
6. 触摸验证一次只做一个动作；用日志、截图和等待计时形成闭环。
7. 构建成功只算编译验证，硬件验收必须记录画面、日志、交互和待测项。
8. 每次对话结束执行 `session-distill` 六触发器判定。

## 6. 剩余风险

- 尚未完成 24 小时内存、自动重连和刷新性能长测。
- GT911 同时观察到 `0x14` 与 `0x5D`，当前双地址探测已覆盖，但不同批次硬件仍需
  四角坐标验证。
- 天气服务与官方免费服务政策可能变化，以服务方当前条款为准。
- 上游持续更新，必须按 `UPSTREAM.md` 定期人工评审合并。
