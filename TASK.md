# TASK（当前改造任务入口）

本仓库是 `78/xiaozhi-esp32` 的 fork，目标是把 **ESP32-S3-BOX-3** 改造成一台「常驻桌面 AI 助手」：

- 常驻待机，不深度睡眠/不自动熄屏；
- 待机有人物形象；无人时显示大时钟 + 天气；
- 保留小智官方免费服务（`xiaozhi.me`、默认 OTA、Qwen 实时语音）；
- 富交互 UI：聆听 / 思考 / 回答 / 通知 / 错误；
- 使用 BOX-3 触摸屏做基础交互。

## 实现方请从这里开始

1. 读 [`docs/rich-ui/05-implementation-brief.md`](docs/rich-ui/05-implementation-brief.md)。
2. 读 [`docs/rich-ui/01-requirements.md`](docs/rich-ui/01-requirements.md)、[`02-ui-spec.md`](docs/rich-ui/02-ui-spec.md)、[`03-technical-design.md`](docs/rich-ui/03-technical-design.md)。
3. 看视觉草图：[`docs/rich-ui/mockups/ui-scenes.png`](docs/rich-ui/mockups/ui-scenes.png)。
4. 按 `04-roadmap.md` 的阶段实施，每个阶段保持可编译、可回退。

## 基线

- 上游：`78/xiaozhi-esp32` @ `c2b74ab904fb51523f62ff3268f2f90f8482bc72`
- SDK：ESP-IDF `release/v6.1`（最低 v6.0.1）
- 板卡：`main/boards/espressif/esp32-s3-box-3`
- GUI：LVGL 9.5 / `esp_lvgl_port` 2.9

## 约束

- 不改协议/音频/唤醒词/OTA 签名；只加 UI 与服务层钩子。
- 所有 LVGL 访问持锁；不在主循环/音频任务做阻塞 IO。
- 不提交 `sdkconfig`、`build/`、`managed_components/`、密钥/个人数据。
- 关闭 `CONFIG_ESP_BOX3_RICH_UI` 时必须还能编译上游默认 UI。

## 默认决策

中文 UI；城市北京（可 menuconfig）；机器人吉祥物；触摸首版做 GT911（TT21100 作为可选兼容，实机确认后再启用）；夜间降亮度默认关闭；雨雪粒子默认开启；新仓库 public/MIT。
