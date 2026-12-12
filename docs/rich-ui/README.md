# ESP32-S3-BOX-3 小智「常驻桌面」富 UI 改造文档

本目录是改造的需求与设计基线。M0 已完成，M1 UI 骨架已进入实现与构建验证。

| 文档 | 内容 | 状态 |
| --- | --- | --- |
| [01-requirements.md](01-requirements.md) | 背景、目标、功能/非功能需求、验收标准、风险 | 已确认 |
| [02-ui-spec.md](02-ui-spec.md) | 320×240 屏幕布局、场景、人物、动效、触控、文案 | 已确认 |
| [03-technical-design.md](03-technical-design.md) | 代码架构、模块、数据结构、线程模型、Kconfig、构建方案 | 已复核 |
| [04-roadmap.md](04-roadmap.md) | 分阶段实施计划、工作项、测试与交付清单 | 已更新 |
| [05-implementation-brief.md](05-implementation-brief.md) | **给 Codex / 实现方的任务说明（入口）** | 可执行 |
| [06-acceptance.md](06-acceptance.md) | 构建、烧录、实机日志和待验收项 | 持续更新 |
| [07-session-retrospective.md](07-session-retrospective.md) | 整个改造会话的成功、失败与可复用经验 | 已完成 |
| [08-progress.md](08-progress.md) | **进度台账（唯一进度事实来源）** | 2026-12-12 审计 |
| [09-ui-interaction-map.md](09-ui-interaction-map.md) | **UI 思维导图：目标 / 实机 / 差距对照** | 2026-12-12 建立 |
| [mockups/ui-scenes.png](mockups/ui-scenes.png) | 6 个核心场景的**目标**视觉草图（Pillow 生成） | 参考 |
| [mockups/ui-target-vs-actual.png](mockups/ui-target-vs-actual.png) | **目标 / 代码实际 / 实机截图** 三列对照 | 2026-12-12 建立 |

![UI scenes](mockups/ui-scenes.png)

![目标 vs 代码 vs 实机](mockups/ui-target-vs-actual.png)

## 给实现方的入口

如果只把一份文件交给 Codex，交给 [`05-implementation-brief.md`](05-implementation-brief.md)；它包含任务、默认决策、硬约束、实施顺序、文件清单、构建命令和验收模板。其余文档是细节依据。

## 一句话方案

在 `78/xiaozhi-esp32` 基础上做一个 **ESP32-S3-BOX-3 专用分支**：保留小智官方免费服务、语音链路和 OTA，新增一套基于 LVGL 9 的「场景化富 UI」——常驻待机人物、无人在场时的时间/天气仪表、聆听/思考/回答动效、触摸交互和通知系统。

## 当前实现进度

> 详细台账见 [`08-progress.md`](08-progress.md)（含固件一致性验证与待修问题清单）。

- M0 文档基线完成。
- M1 已落地 `Display` 场景接口、`RichUiDisplay` 骨架、状态栏电池/静音/网络逻辑、Application 状态映射、Kconfig/CMake 和 BOX-3 条件实例化。
- M2 已落地 SNTP/广州 Open-Meteo 天气、60 秒环境模式、人物呼吸/眨眼和矢量天气图标；实机时间、天气和官方服务验证通过。
- M3 已落地 Listening/Thinking/Speaking 动效、三句字幕缓存、GT911/TT21100 自动探测、LVGL 触摸输入和环境模式点击退出。
- M4 已加入 16 px Noto CJK 静态子集、官方固件自动覆盖保护和富 UI 开/关构建矩阵；**24 h 长稳、帧率、天气/触摸关闭两种构建组合尚未验证**。
- 环境模式底部提示仍为英文硬编码、天气卡无 30 s 冷却、环境模式布局偏离 §5.5 —— 详见 `08-progress.md` §5。
- 实机实测另发现两处**视觉严重**缺陷：说话时用户/助手字幕重叠且下行被裁、环境模式大时钟因 `transform_scale` 右移侵入天气卡。定位与修复建议见 [`09-ui-interaction-map.md`](09-ui-interaction-map.md) §5。
- 最新富 UI 固件应用大小 `0x2A6B60`，应用分区余量 33%；实机 GT911、语音全链路、官方 OTA/MQTT、天气请求和局域网截图均通过。

## 基线

- 上游：`https://github.com/78/xiaozhi-esp32`，基线 commit `c2b74ab904fb51523f62ff3268f2f90f8482bc72`（2026-12-11）
- 上游版本：`PROJECT_VER=2.6.0`，Git describe `v2.6.0-55-gc2b74ab`；版本台账见 [`UPSTREAM.md`](../../UPSTREAM.md)
- 硬件：ESP32-S3-BOX-3，2.4 英寸 320×240 SPI 彩屏；触摸按官方 BSP 顺序优先 GT911，失败后回退 TT21100；ES8311 + ES7210 音频。依据：[官方硬件概览](https://github.com/espressif/esp-box/blob/master/docs/hardware_overview/esp32_s3_box_3/hardware_overview_for_box_3_cn.md)、[ESP-BSP BOX-3 实现](https://github.com/espressif/esp-bsp/blob/master/bsp/esp-box-3/esp-box-3.c)
- SDK：ESP-IDF `release/v6.1`（最低 v6.0.1）
- GUI：LVGL 9.5（工程已锁定 `lvgl/lvgl ~9.5.0`）、`esp_lvgl_port ~2.9.0`
- 服务：小智官方 `xiaozhi.me` 免费服务，默认 OTA `https://api.tenclass.net/xiaozhi/ota/`
- 默认配置：广州、`CST-8`；官方 OTA 配置/激活保留，官方固件默认不自动覆盖富 UI

## 重要说明

- 本文档中的天气服务使用 Open-Meteo（免 Key），免费额度与商用条款以官方页面为准。
- 小智官方免费服务的额度、模型和激活政策可能调整；以 `xiaozhi.me` 当前页面为准。
- 触摸控制器按官方 BSP 方式探测：GT911（0x5D/0x14）优先，TT21100（0x24）回退；两者都失败时不影响 BOOT/语音。
- 没有人体存在传感器时，「没人」用**空闲超时**判定；后续可接 BOX-3-SENSOR 底座的雷达。
- 仓库：直接使用已有 public fork [`qq564139153/xiaozhi-esp32-box3-rich-ui`](https://github.com/qq564139153/xiaozhi-esp32-box3-rich-ui)，保留上游 fork 关系与 LICENSE；`78/xiaozhi-esp32` 作为 `upstream` remote。
