---
name: xiaozhi-esp32-box3-rich-ui-knowledge
description: >-
  沉淀自 AI Knowledge Hub 的 xiaozhi-esp32-box3-rich-ui 项目专属经验（设备实测/事故记录/项目代码事实/本项目规则）。仅对本项目成立；跨项目通用方法留在 hub。
---

# xiaozhi-esp32-box3-rich-ui 项目经验

> 从 AI Knowledge Hub 迁入的 19 条 xiaozhi-esp32-box3-rich-ui 项目专属记录，按原 journal 顺序逐条保留。

## 何时用

排查或继续推进 xiaozhi-esp32-box3-rich-ui 项目时，先查本技能是否已有同类实测结论/事故记录，避免重复踩坑。
本技能只存项目事实；跨项目通用方法仍以 hub 技能为准。

## 迁入记录（原 journal 条目）

### 2026-12-11 xiaozhi BOX-3 富 UI 改造的代码扩展点与坑（需求文档阶段）
- 现象：xiaozhi 默认 UI 信息量低；计划用独立 Display 子类 + StandbyService 做常驻人物/时间天气/对话场景，先产出 docs/rich-ui 01-05
- 根因：LcdDisplay::SetTheme 会解引用默认控件；FatalError 无入口；TT21100 地址是 0x24；Idle 有 last_error_message_ 守卫；错误走 MAIN_EVENT_ERROR/Alert
- 修法：富 UI 重写 SetTheme/UpdateStatusBar/电池逻辑；GT911 为 P0、TT21100 可选；LVGL 9.5 内置 CJK16 + Montserrat 48；esp_lvgl_port 2.9；build.py 板卡参数用 espressif/esp32-s3-box-3
- 涉及：docs/rich-ui/01-05; TASK.md; commit 502f1d3; main/boards/espressif/esp32-s3-box-3
- 状态：已验证

### 2026-12-11 xiaozhi BOX-3 富 UI 评审复核：字体、时区、版本基线
- 现象：复核文档与 c2b74ab 代码：上游 PROJECT_VER=2.6.0，git describe=v2.6.0-55-gc2b74ab；官方 BSP 的 BOX-3 先探测 GT911 0x5D/0x14，再探测 TT21100 0x24。
- 根因：LVGL 9.5 内置 SourceHanSansSC 16 CJK 只覆盖固定字符集，所需 UI 文案中的“嗨/按/雾/连”等缺字；Ota::CheckVersion 已把 timezone_offset 加到 time_t，若 StandbyService 再设置 CST-8 并用 localtime 会双加时区。
- 修法：实现前把静态文案改成仓库内生成的子集字体；时间统一为 UTC 或固定偏移并用 gmtime_r 格式化，避免与 OTA set local epoch 冲突；新增 UPSTREAM.md 记录 PROJECT_VER、tag/describe、commit 与合并检查。
- 涉及：esp32-s3-box-3-xiaozhi; TASK.md; docs/rich-ui/03-technical-design.md; main/ota.cc; main/CMakeLists.txt:12; espressif/esp-bsp esp-box-3
- 状态：已验证

### 2026-12-11 xiaozhi 手工维护 fork 的官方 OTA 覆盖风险与版本标记
- 现象：BOX-3 富 UI fork 基线为 PROJECT_VER=2.6.0、c2b74ab=v2.6.0-55-gc2b74ab，但板卡与官方 esp-box-3 相同；Ota::CheckVersion 遇到更高 firmware.version 会自动下载升级，force=1 还能覆盖版本比较。
- 根因：保留官方 OTA 配置/激活链路与手工维护定制固件存在冲突；仅记录基线 commit 不能阻止官方新版本覆盖定制 UI。
- 修法：新增 UPSTREAM.md 记录 PROJECT_VER、git describe、commit、同步日期与冲突文件；编码前确认策略：禁自动固件覆盖并手工合并、使用足够高的数值 fork 版本，或改唯一板卡身份（后者有服务兼容风险）。
- 涉及：main/ota.cc; main/application.cc:524; CMakeLists.txt:12; docs/rich-ui/03-technical-design.md; TASK.md
- 状态：已验证

### 2026-12-11 xiaozhi BOX-3 富 UI 最终需求决策
- 现象：用户确认保留官方 OTA 配置/服务器时间/激活但默认跳过固件自动覆盖；触摸 GT911 优先并对 TT21100 自动回退；城市广州/CST-8；环境模式天气卡刷新但不退出；仓库名 xiaozhi-esp32-box3-rich-ui。
- 根因：这些选择同时影响 OTA 安全性、官方服务兼容、触摸批次、时区和交互语义，必须在编码前固化。
- 修法：已更新 TASK/01-05、README 和 mockup，并新增 UPSTREAM.md 记录 PROJECT_VER=2.6.0、v2.6.0-55-gc2b74ab、完整 commit 与手工上游同步流程；文档尚未提交。
- 涉及：xiaozhi-esp32-box3-rich-ui; TASK.md; UPSTREAM.md; docs/rich-ui; render_mockups.py
- 状态：已验证

### 2026-12-12 XiaoZhi ESP32-S3-BOX-3 rich UI M1 build pitfalls
- 现象：Rich UI and CONFIG_ESP_BOX3_RICH_UI=n fallback both built with ESP-IDF v6.1.1; the rich app kept 34% free in the 0x3F0000 app partition.
- 根因：LVGL 9.5 style color setters do not accept raw uint32_t; build.py --config accepts CONFIG_X=n but rejects '# CONFIG_X is not set'; ESP-BSP probes GT911 0x5D/0x14 before TT21100 0x24.
- 修法：Use --language zh-CN --wake-word nihaoxiaozhi; wrap RGB values with lv_color_hex; use a temporary board config overlay with CONFIG_ESP_BOX3_RICH_UI=n for fallback builds; keep upstream as remote and push fork via origin.
- 涉及：C:\Users\sean\project-code\esp32-s3-box-3-xiaozhi; https://github.com/qq564139153/xiaozhi-esp32-box3-rich-ui
- 状态：已验证

### 2026-12-12 XiaoZhi BOX-3 M2 flashed and weather verified on hardware
- 现象：ESP32-S3-BOX-3 on COM4 booted the M2 rich UI build; serial runtime log showed Open-Meteo HTTPS success and WeatherClient parsed 13.9 C, WMO code 51, humidity 84%.
- 根因：M2 weather task uses NetworkInterface::CreateHttp on a dedicated FreeRTOS task; SNTP/TZ initialized after network connection and OTA time is kept in UTC.
- 修法：Build with --language zh-CN --wake-word nihaoxiaozhi and flash on COM4; expect the first weather request shortly after Wi-Fi connects, then observe ambient mode after 60 seconds idle.
- 涉及：C:\Users\sean\project-code\esp32-s3-box-3-xiaozhi; main/standby/standby_service.cc; main/standby/weather_client.cc
- 状态：已验证

### 2026-12-12 ESP32-S3-BOX-3 rich UI M2-M4 实机收尾
- 现象：富 UI 出现“聆听中”重复；官方 OTA 配置项声称跳过自动升级，但实机仍会进入自动升级路径。
- 根因：顶部状态栏、场景标题和详情各绘制一次状态；基类通知定时器又无条件恢复状态标签；CheckNewVersion 未读取 rich UI 的 manual-sync 配置。
- 修法：对话场景只保留标题并隐藏顶部状态；富 UI 自管 toast 恢复；在 Application::CheckNewVersion 增加 rich-ui/manual-sync 防覆盖门；加入 GT911/TT21100 探测、LVGL 触摸、16px CJK 子集和富 UI 开/关构建矩阵。
- 涉及：repo esp32-s3-box-3-xiaozhi commit 7865430; docs/rich-ui/06-acceptance.md
- 状态：已验证

### 2026-12-12 ESP32-S3-BOX-3 rich UI 字体、截图与网络初始化实机排障
- 现象：静态 CJK 字体编译成功但实机文字全空；本地截图颜色错误；截图 HTTP 服务上线后设备持续重启闪屏。
- 根因：字体使用了默认压缩字形而项目链路要求 no-compress；LVGL 9.5 RGB565 快照被重复 bswap16；httpd_start 在 LWIP 就绪前执行，触发 tcpip Invalid mbox。
- 修法：按 78/xiaozhi-fonts 参数用 lv_font_conv 1.5.3 --no-compress --no-prefilter 重建字体；移除快照重复字节交换；把 SnapshotServer 启动移到 HandleNetworkConnectedEvent；并把每次对话沉淀规则写入项目 AGENTS.md。
- 涉及：repo xiaozhi-esp32-box3-rich-ui commits b759985, 54e10fa; docs/rich-ui/07-session-retrospective.md
- 状态：已验证

### 2026-12-12 小智UI哭脸嘴与天气页全身头像
- 现象：用户反馈机器人嘴向下弯像哭脸；天气待机页头像只有头、缺小啾啾/身体/手脚/动作
- 根因：SetSmileCurve 用 base_y - depth*(1-t*t)，LVGL +y 向下，中心 y 变小=抬高成哭嘴；天气页是手写的 head-only 迷你控件，与聊天页 AvatarWidget 两套代码
- 修法：改为 base_y + depth*(1-t*t) 让中心下沉；天气页复用 AvatarWidget(scale 0.42)，删 ApplyMiniMood/TickMiniAvatar 约100行；像素采样断言中心y=107>两端y=101，区域计数证明 tuft/手脚存在，帧差53-174px证明动画运行
- 涉及：main/display/rich_ui/avatar.cc; rich_ui_display.cc; docs/rich-ui/08-progress.md §5.2; commit cb483cb
- 状态：已验证

### 2026-12-12 小智UI点阵笑嘴改连续曲线
- 现象：用户指出7点笑嘴像"点点点"不精致，三页嘴型不一致
- 根因：7个独立圆点拼弧在低分辨率读成省略号；说话态切矩形条、聆听态换色换宽，看起来像不同嘴
- 修法：改用 LVGL 9 的 lv_line：13点抛物线、圆头线帽、成员数组长期持有；SetSmileCurve 成唯一入口，三页/说话/聆听共用，说话只变宽变深。像素验证 gaps=0、中心下沉5.5px
- 涉及：main/display/rich_ui/avatar.cc; docs/rich-ui/08-progress.md §5.3; commit 8f2a29b
- 状态：已验证

### 2026-12-12 小智UI嘴型五次迭代：填充色块胜于描边，并用裁剪盒统一所有表情
- 现象：机器人嘴型连续被用户否决四次：圆角矩形读作横杠、7点阵读作省略号、lv_arc 笔画跑到眼睛上、lv_line 曲线无体积感且说话只能改宽度
- 根因：低分辨率（320x240、面部约92x60）下描边类图元会被抗锯齿吃掉，读者只看到噪点或断点；而「说话」需要开合的体积变化，线条无法表达
- 修法：改用「圆 + 裁剪盒」：clip_corner 裁剪一个比盒子高的圆，露下帽=碗形笑嘴（内含小舌头，宽2/5深1/2）、露上帽=皱眉、depth>=width 露整圆=惊讶o；Tick 里改裁剪高度即开合。一个 ApplyMouthShape() 覆盖三页与全部情绪。像素扫描验收：宽度 26->24->20->12 单调收窄=圆底，y=109 起 n<width=舌头缺口
- 涉及：repo esp32-s3-box-3-xiaozhi main/display/rich_ui/avatar.cc; docs/rich-ui/08-progress.md 5.4; hub skills/esp-idf-lvgl-font-snapshot
- 状态：已验证

### 2026-12-12 扩展底座在第二条 I2C 总线上；充电灯亮不等于 MCU 能读电池
- 现象：ESP32-S3-BOX-3 插上 SENSOR 底座后，主机总线扫不到任何底座设备；用户又指出底座有 18650 且充满时指示灯由红变绿，怀疑能读电量
- 根因：底座走独立 I2C（官方 BSP: BSP_I2C_DOCK_SCL=GPIO40 / SDA=GPIO41），只扫主机总线（GPIO8/18）必然全部缺席。而红绿指示灯由底座自己的充电 IC 驱动，与 MCU 能否读电量无关
- 修法：两条总线都扫：主机 0x14/0x18/0x40/0x68，底座 0x28/0x38（0x38=AHT30 温湿度）。扫不到电量计(0x55/0x34)后加 /adc 诊断端点，拔电池与装电池各读一次对比：GPIO1/GPIO3 读数无差异，且二者分别是静音键与触摸中断脚——结论是底座未把电池电压引到 MCU 可读引脚，UI 应隐藏电池槽而非画残缺图标。扫描必须放在日志初始化之后，否则日志被丢弃看起来像无设备
- 涉及：repo esp32-s3-box-3-xiaozhi main/boards/espressif/esp32-s3-box-3/esp_box3_board.cc; docs/rich-ui/13-hardware-and-base.md; hub skills/esp-idf-lvgl-font-snapshot
- 状态：已验证

### 2026-12-12 设备喇叭叫人：无人值守调试时用 /notify 端点把操作者叫回设备旁
- 现象：需要人配合验证（拔插电池、确认某个瞬间画面），但操作者已离开电脑；串口日志再多也无法传达
- 根因：验证流程默认有人在设备旁；缺少设备到人的单向通知通道
- 修法：加 GET /notify?repeat=N&sound=welcome|exclamation|popup，经 Application::Schedule() 投递到主任务再 PlaySound（不能在 HTTP 服务任务里直接调，音频服务非线程安全）。默认用 welcome 语音提示——短提示音 popup/exclamation 在实机上太轻，跨房间听不到；welcome 是完整语音句，用户确认能听到。重复间隔 1200ms 让语音说完
- 涉及：repo esp32-s3-box-3-xiaozhi main/standby/snapshot_server.cc; docs/rich-ui/11-debug-toolchain.md
- 状态：已验证

### 2026-12-12 小智UI碗形嘴与像素验证窗口教训
- 现象：用户给官方参考图要求嘴是填充碗形+舌头+说话开合；细线弧仍被判不精致
- 根因：线/点只能画轮廓，画不出"开口碗+舌头"的填充感；另一次像素验证把 0.42 缩放下的双脚（同色、y206）误当嘴（y176 窗口过高的那帧其实是待机页）
- 修法：裁剪盒+单个圆形子对象：露下帽=笑碗、上帽=皱眉、整圆=惊讶 o；Tick 里每200ms改 depth/width 得说话感；舌头取碗宽2/5、深1/2。验证脚本窗口必须按几何推导并排除肢体。参考图与用户帧已入库 docs/rich-ui/mockups/
- 涉及：main/display/rich_ui/avatar.cc ApplyMouthShape; docs/rich-ui/08-progress.md §5.4; commits 3d70a55/4a07f14/3d82f95
- 状态：已验证

### 2026-12-12 AT581x雷达存在信号走GPIO；调度器崩溃实为LVGL栈溢出
- 现象：BOX-3底座0x28被误判为未知I2C芯片；后又出现vPortYieldFromInt随机崩溃，回溯CORRUPTED
- 根因：0x28是AT581x，存在信号在GPIO21；崩溃=LVGL任务栈仅剩68B+开机音片段规格(48k/20ms)与解码器(24k/60ms)不一致；PATH超8191致ninja找不到python且flash烧了旧固件
- 修法：按型号/ESPHome驱动查清；xTaskGetHandle+高水位定位；task_stack调12288；片段重生成为SILK 60ms；PlaySound改后台任务；PATH去重
- 涉及：ai-knowledge-hub skills: embedded-capability-gates, esp-idf-lvgl-font-snapshot
- 状态：已验证

### 2026-12-12 LVGL 标签的子对象对齐基准是内容区，不含内边距
- 现象：在通知横幅底部加雷达图标：加大 pad_bottom 后用 LV_ALIGN_BOTTOM_MID 偏移 0，图标会落在文字下方内边距之上而不是横幅底缘
- 根因：lv_obj_align / lv_obj_align_to 的 BOTTOM_* 以父对象 content area 为基准（扣除 padding）；字库(Material Symbols 子集)没有雷达字形
- 修法：y 偏移 = 额外内边距；图标用同心圆 lv_obj 绘制；徽标挂为横幅子对象，随横幅隐藏；/state 增加可见性布尔字段并用 '前后两次 state 都为真' 对齐截图
- 涉及：rich_ui_display.cc ShowNotificationInternal / BuildRadarBadge
- 状态：已验证

### 2026-12-12 LVGL 对话刷新整屏闪：视图没换也无条件淡入
- 现象：修过一次「每句字幕重放场景」后，语音对话刷新文字时仍整屏闪一下，像低帧率
- 根因：listening/thinking/speaking 同在一个 main_view_，但每次状态切换 ApplyScene 都把视图 opa 置 0 再淡入 180ms，与字幕出现同时发生；LVGL add/remove_flag(HIDDEN) 与 lv_label_set_text 也不判重，一律失效重绘
- 修法：记录 shown_view_，仅真正换视图时才隐藏/置顶/淡入；气泡显隐与标签文本仅在变化时才写；验证用注入点击走完一轮对话，连采 /snapshot.jpg 看帧字节数无骤降
- 涉及：ESP32-S3-BOX-3 xiaozhi rich_ui_display.cc; scripts/sample-frames.ps1
- 状态：已验证

### 2026-12-12 字体生成脚本把中文注释也收进字库
- 现象：gen-rich-ui-fonts.ps1 扫描源码全部汉字含注释；仓库要求新增注释写中文后字形数 295 变 909，两个字体多约 250KB 固件，这些字永不显示
- 根因：收集器按字符扫文件，不区分字符串字面量与注释
- 修法：用交替正则只取字符串字面量，跳过注释与字符字面量，字形回到 352
- 涉及：scripts/gen-rich-ui-fonts.ps1; esp32-s3-box-3-xiaozhi
- 状态：未验证

### 2026-12-12 ESP32-S3 ADC 通道号不等于 GPIO 号（BOX-3 底座电池误判为读不到）
- 现象：旧探测把 GPIO 编号直接传给 adc_oneshot_config_channel，读到的『GPIO1/GPIO3』实为 GPIO2(MCLK)/GPIO4(LCD DC)，GPIO10 传成不存在的通道 10 被静默跳过，据此误判『电池未接到 ADC』；探测还把 MCLK/LCD DC 引脚切成模拟输入。
- 根因：ESP32-S3 ADC1 通道 N 对应 GPIO(N+1)；必须用 adc_oneshot_io_to_channel() 映射。换用后 GPIO10(ADC1_CH9, 约4:1分压) 读到 4.03V，与社区资料一致。AP5056 指示灯不接 MCU，充电状态只能按电压走势推断。
- 修法：用 adc_oneshot_io_to_channel + 6dB + curve fitting 校准 + 多次采样取中间段；ADC 结论必须有『换引脚/拔插电池读数有差异』的对照，且先核对通道映射再下结论。新增 .cc 需先 idf.py reconfigure。
- 涉及：esp32-s3-box-3-xiaozhi main/boards/espressif/esp32-s3-box-3/dock_battery.cc docs/rich-ui/13-hardware-and-base.md
- 状态：已验证

