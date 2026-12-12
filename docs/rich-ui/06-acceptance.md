# 06 构建与实机验收记录

记录日期：2026-12-12（Asia/Shanghai）

## 基线

| 项目 | 值 |
| --- | --- |
| 上游基线 | `c2b74ab904fb51523f62ff3268f2f90f8482bc72` |
| `PROJECT_VER` | `2.6.0` |
| ESP-IDF | `v6.1.1` |
| LVGL | `9.5.0` |
| `esp_lvgl_port` | `2.9.3` |
| 板卡构建名 | `esp-box-3` |
| 语言 / 唤醒词 | `zh-CN` / `wn9_nihaoxiaozhi_tts` |

## 构建矩阵

| 配置 | 结果 | 应用大小 | 应用分区余量 |
| --- | --- | --- | --- |
| 富 UI 开启 | 通过 | `0x2A6B60` | 33% |
| 富 UI 关闭（临时回归配置） | 通过 | `0x296420` | 34% |

富 UI 关闭时使用默认 `LcdDisplay` 路径；临时回归配置未提交。默认构建仍保持
`CONFIG_ESP_BOX3_RICH_UI=y`。

## 烧录与启动

COM4 烧录结果：

- bootloader、分区表、OTA data、assets 和 app 均完成写入与哈希校验。
- 启动检测到 `GT911 touch at 0x14`。
- GT911 初始化成功后注册 LVGL 触摸输入。
- SNTP 使用 `CST-8`。
- 官方 OTA `api.tenclass.net` 返回当前版本最新，MQTT 激活完成。
- 唤醒词模型加载为 `wn9_nihaoxiaozhi_tts`。

本地画面检查接口：

```text
http://<device-ip>:8080/snapshot.jpg
```

该接口只在富 UI 构建中启用，复用 `Display::SnapshotToJpeg()`，用于同一局域网内
直接抓取实机画面，不需要把照片经聊天软件转发。

实机截图验证同时发现并修复：

- LVGL 9.5 的 RGB565 快照无需再手工交换字节；旧逻辑会改变颜色通道并产生色边。
- 静态字体必须按 `78/xiaozhi-fonts` 相同链路使用 `--no-compress
  --no-prefilter`，压缩格式在该板上会导致文字完全不显示。
- 本地 HTTP 截图服务必须在 `Network connected` 之后启动；早于 LWIP 初始化会
  触发 `Invalid mbox` 并形成重启闪屏。

Open-Meteo 广州天气实测：

```text
WeatherClient: Weather updated: 13.7 C, code=51, humidity=84%
```

语音链路实测：

- `idle -> connecting -> listening -> speaking -> listening` 状态正常。
- 用户语音识别、服务端回答、音量和亮度 MCP 调用均成功。
- 唤醒词、AEC、音频编解码保持可用。

## 缺陷修复验证

- “聆听中...”不再同时占用顶部状态栏、场景标题和详情；顶部状态在对话场景隐藏。
- Listening 显示“聆听中... / 请说话”，Thinking 显示“思考中 / 正在理解你的问题”。
- 通知定时结束后的状态恢复改由富 UI 控制，不会再无条件恢复重复的顶部状态文字。
- 静态中文改用仓库内 16 px Noto CJK 子集，运行时聊天仍使用主题 CJK 字体。
- 官方新固件只记录提示，不再自动覆盖富 UI 固件；激活和官方配置同步保留。

## 测试说明

`python -m unittest discover -s scripts/tests -v` 共运行 185 项。当前 Windows
环境出现 12 项基础设施错误，原因是临时目录文件被占用、缺少项目使用的 host
C/C++ 工具链，以及系统 Git 不支持测试所需的 `git init -b` 用法；这些错误与本
次显示/待机模块无关。针对 BOX-3 的富 UI 开、关两条 ESP-IDF 实机构建均通过。

错误全部位于 `test_build` / `test_ci_selection` / `test_ogg_demuxer`。

## 待实机验收

- 触摸四角与中心坐标方向，确认 GT911 无需额外镜像。
- 环境模式点击退出、天气卡刷新并保持环境模式。
- Listening/Thinking/Speaking 环与声波柱目视检查。
- 雨雪粒子仅在对应天气显示。
- 连续 24 小时运行、堆内存曲线、刷新帧率和自动重连。

## 2026-12-12 11:00 复验补充

对 `HEAD=54e10fa` 重新审计，确认设备固件与当前源码一致（详见
[`08-progress.md`](08-progress.md) §2）：

- 重新 `idf.py build` 通过，`0x2a6b60`，余量 33%，与设备上运行的固件同尺寸。
- `xiaozhi_flashed.bin` 与 `xiaozhi.bin` 仅 65 字节不同（ELF SHA256 字段 + 尾部哈希），
  AppDescr 版本与构建时间一致 → 同一次构建。
- 串口：`GT911 touch at 0x14`、`SNTP timezone CST-8`、`Activation done`、
  `Weather updated: 19.0 C, code=51, humidity=70%`、截图端点启动正常。
- 截图：待机场景与 60 s 后的环境模式均正常，雨粒子显示正确；停放 6 分钟以上无重启，
  `free sram` 稳定在约 128 KB。

同时确认的遗漏（待修）：

- 环境模式底部提示仍是英文硬编码 `"Tap weather to refresh"`，且未实现 10 s 淡出。
- 天气卡点击无 30 s 冷却。
- 环境模式布局与 `02-ui-spec.md` §5.5 存在差异（天气卡尺寸、最高/最低/湿度分行、
  迷你人物、「我在这儿」气泡、300 ms 淡入、日期格式）。
