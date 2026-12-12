# 12 开源 UI 项目调研参考

> **来源**：项目所有者与 ChatGPT 的调研对话原文（原文件 `参考资料.md`），
> 2026-12-12 移入文档目录并纳入版本控制，作为「这个 UI 想做成什么样」的外部依据。
>
> **性质**：第三方调研笔记，**不是本项目的事实来源**。其中的项目成熟度、星数、
> 许可证描述均未经本项目核实；引用前请以各项目官方仓库为准。
> 本项目的实际设计与进度以 [`02-ui-spec.md`](02-ui-spec.md)、[`08-progress.md`](08-progress.md) 为准。
>
> **对本项目的实际影响**：确认了技术选型（LVGL 9 + ESP-IDF）与「手机 OS 式 Shell」方向，
> 并直接促成两项设计决策：
> 1. 顶部下滑面板做成**独立 Overlay**（而非普通页面），见 `02-ui-spec.md` §5.13；
> 2. 场景/覆盖层分层，见 `11-debug-toolchain.md` 的层级排查方法。
>
> 调研里提到的具体项目（ESP-Brookesia / FlxOS / AmoledOS 等）本项目**均未移植代码**，
> 只借鉴了架构思路。

---

esp32 s3 丰富的UI系统 GitHub 项目
如果你想在 ESP32-S3 上实现比较丰富、接近智能设备或小型桌面系统的 UI，我建议重点关注基于 LVGL、Arduino_GFX、ESP-IDF 的开源项目。

ESP32-S3 性能已经足够运行比较复杂的嵌入式 GUI，包括：

多页面 UI、动画、渐变、圆角卡片。

仪表盘、图表、进度条、触摸交互。

Wi-Fi、蓝牙、系统设置界面。

音乐播放器、天气时钟、智能家居控制面板。

类似手机、智能手表的桌面交互。

下面按项目成熟度和 UI 丰富程度筛选。

1. 值得研究的 GitHub 项目
以下项目不是单纯的 LVGL 控件 Demo，而是有完整应用界面、页面结构和交互逻辑的项目。

Remote WebView shows HA web dashboard on ESP32-S3-based screen - Share your Projects! - Home Assistant Community
1. esp32s3-lvgl-terminal

中文项目，优先推荐
Lee-Stone · ESP32-S3 + LVGL + FreeRTOS

包含桌面、设置、天气、音乐、串口终端、AI 语音、小游戏、日历等。

适合：研究完整智能终端 UI 和模块化应用。

GitHub 源码
ESP32-S3 2.06inch AMOLED Touch Watch Development Board, 32-bit LX7 Dual-core Processor, 410×502 Pixels, QSPI Interface, Onboard Dual Digital Microphones Array, ESP32 With Display | ESP32-S3-Touch-AMOLED-2.06
2. Smartwatch-ESP32

UI 完整度很高
muki01 · LVGL 9.6 · Arduino

包含多个表盘、应用启动器、快捷设置、通知、音乐、天气、闹钟、运动记录等。

适合：研究页面切换、动画、组件封装和系统 UI 架构。

GitHub 源码
Matouch ESP32S3 AMOLED 1.8" & LVGL Made a Beautiful Ui : 4 Steps - Instructables
3. ESP32-S3-Smartwatch

Melaja · LVGL + Arduino_GFX

包含智能手表界面、文件浏览器、图片查看、音频播放器等。

适合：研究多媒体 UI、图片渲染和文件管理。

GitHub 源码
CNX Software (@cnxsoft) on X
4. JNKWatch

LVGL 9 · ESP32-S3 · Android 配套应用

比较有意思的是同一套 UI 源码支持 PC 模拟器和真实 ESP32-S3 硬件。

适合：研究 UI 与硬件驱动解耦、跨平台 UI 开发。

GitHub 源码
ESP32-S3 1.69寸圆角LCD显示触摸屏WiFi蓝牙陀螺仪QMI8658传感器适用于Arduino
5. esp32s3watch

survivorhao · ESP-IDF 5.4.2 · LVGL

使用事件循环、发布订阅模式和独立 LVGL 任务，架构比较规范。

适合：研究 ESP-IDF 工程架构和大型 UI 项目组织。

GitHub 源码
2. 不要忽略这几个 UI 框架
如果你想自己开发一套漂亮的 ESP32-S3 UI，而不是直接移植某个项目，下面几个值得关注。

LVGL学习笔记 | 01 - LVGL PC模拟器初体验_51CTO博客_lvgl界面
LVGL

首选
嵌入式 GUI 核心框架。支持动画、图表、列表、键盘、触摸、主题、页面管理等。

GitHub / lvgl
Slint 1.15 Released — Slint Blog
Slint
声明式 UI 框架，使用类似 QML 的方式编写界面，支持嵌入式设备。
ESP32-S3 可行性需要结合具体显示驱动、内存和目标配置验证。

GitHub / slint
EEZ Studio：一款免费的开源跨平台低代码可视化工具，为开发者带来一个LVGL GUI设计的免费开源工具 - ESP-32
EEZ Studio
可视化 UI 设计工具，可配合 LVGL 开发嵌入式界面，减少手写控件布局的工作。

GitHub / eez-open/studio
3. 我最推荐的技术组合
如果目标是做一个拥有丰富交互体验的 ESP32-S3 智能终端，我会这样选：

技术

推荐方案

用途

MCU

ESP32-S3

主控

系统

ESP-IDF 5.x

底层、任务、驱动

GUI

LVGL 9.x

UI 核心

UI 设计

EEZ Studio

可视化设计

显示驱动

ESP LCD / LovyanGFX

屏幕渲染

触摸

GT911 / CST816 等

触摸交互

动画

LVGL Animation

页面和控件动画

资源

PSRAM + Flash

图片、字体、缓存

尤其推荐 LVGL，原因是它的控件体系比较成熟，而且上述智能手表和智能终端项目已经证明它适合复杂交互界面。

GitHub
+2

4. 先看这些项目的实际效果
Часть 2: Создание пользовательского интерфейса на дисплее Guition с ESPHome и библиотекой LVGL / Хабр
智能家居控制台

ESP32-S3-LCD-Driver-Board | WaveShare Documentation Platform
音乐播放器

Esp32 S3 Lvgl 5 Inch 800*480 WiFi&Bluetooth Development Board LCD Lvgl Display TFT Module Smart Display Screen with Touch Screen Display - LCD Display and TFT Display price
系统设置中心

Build your UI with AI - General discussion - LVGL Forum
数据仪表盘

5. 我想确认一下你的开发方向
ESP32-S3 的 UI 项目有很大区别，尤其是屏幕和内存配置。

1. 你想开发什么类型的 UI？


智能终端（类似 Android 桌面系统）

智能家居控制面板

智能手表 / 仪表盘

音乐播放器 / 多媒体系统

工业 HMI / 数据可视化

小游戏 / 游戏 UI
2. 屏幕类型


彩色触摸屏

圆形 AMOLED / LCD

大尺寸 RGB 屏幕

暂时没有确定屏幕
3. 技术框架偏好


不限，优先 UI 效果和性能

ESP-IDF

Arduino

Rust / Embassy
4. ESP32-S3 是否有 PSRAM？


有

没有

不确定
我尤其建议你优先研究 LVGL 9 + EEZ Studio + ESP-IDF。这样可以把 UI 组件、页面管理、业务逻辑分离，采用类似游戏客户端的场景管理和组件化设计。

我看到有些项目，可以做到跟手机OS一样丰富，一样丝滑，顶部有信息栏，顶部下滑有快捷键
明白了。你要找的不是普通的 LVGL 仪表盘，而是 真正具有手机 OS 交互体验的 ESP32-S3 图形操作系统。

你描述的效果包括：

顶部常驻状态栏：时间、电量、Wi-Fi、蓝牙。

从顶部向下滑动：展开通知中心或快捷控制中心。

快捷开关：Wi-Fi、蓝牙、亮度、音量、勿扰模式。

桌面：应用图标、分页、壁纸、文件夹。

底部导航：返回、主页、最近任务。

应用管理：多任务切换、应用保留、动画过渡。

类似 Android / iOS 的卡片、毛玻璃、渐变和丝滑动画。

这类项目通常称为 Embedded Phone OS / Smartwatch OS / UI Shell。

而且我找到了几个与你描述非常接近的开源项目。

1. 最值得看的项目
LVGL + ESP-Brookesia 嵌入式模拟桌面应用开发-易微帮
① ESP-Brookesia Phone

优先研究
Espressif 生态 · ESP32-S3 · 手机式 UI 框架

手机式桌面和应用启动器。

顶部状态栏、电量、Wi-Fi、时钟。

边缘返回、底部上滑、最近任务。

插件式 App 注册和生命周期。

HAL 硬件抽象，便于适配不同开发板。

ESP-Brookesia 官方仓库
另外可以看这个实际硬件移植项目：

ESP32-S3-Touch-AMOLED-1.75C-brookesia
Felix Biego | Portfolio
② ESP32S3_AmoledOS

与你描述最接近
ESP32-S3 · LVGL 9 · ESP-IDF

这个项目明确实现了：

下滑展开 Control Centre。

Wi-Fi、蓝牙、手电筒、常亮、省电、勿扰快捷开关。

亮度和音量滑块。

音乐播放控制。

独立设置页面。

桌面应用管理、文件夹和应用排序。

GitHub 源码
Crowpanel -ESP32 Display-1.28(R) inch 240*240 Round IPS Display Capacitive Touch SPI Screen
③ Oriole

ESP32-S3 · 智能手表系统

顶部下滑显示通知。

快捷设置和应用列表。

手机通知同步。

来电、音乐控制。

手势操作和不同表盘。

GitHub 源码
Smartwatch UI Kit :: Behance
④ Smartwatch-ESP32

LVGL 9 · Arduino

独立 Quick Panel。

通知系统。

桌面和应用启动器。

页面切换动画。

音乐、天气、设置等应用。

GitHub 源码
2. 这几个项目的功能对比
功能

Brookesia

AmoledOS

Oriole

手机式桌面




顶部状态栏




下滑快捷控制

需扩展


部分支持

通知中心

需扩展

未确认


多任务管理



有限

App 生命周期



有限

硬件抽象


项目适配

项目适配

3. 为什么能做到这么丝滑？
关键不只是 LVGL，而是完整的 UI 系统架构。

我建议采用下面这种分层：

System UI

StatusBar · ControlCenter · NotificationCenter · NavigationBar

Window Manager

窗口管理 · 页面栈 · 动画 · 手势 · 多任务

Application Framework

Launcher · Settings · Music · Weather · Games

LVGL 9 + ESP-IDF + FreeRTOS

渲染 · 触摸 · 动画 · 硬件驱动 · 系统任务

特别是顶部下滑快捷面板，应该设计为独立的 Overlay 窗口，而不是普通页面。

这样才能实现：

当前 App 不销毁、不重新创建。

下拉面板覆盖在 App 上面。

背景可以模糊或变暗。

面板支持跟随手指移动。

松手后根据滑动距离决定展开还是收起。

这才是手机 OS 的交互设计思路。

4. 我的最终建议
首选研究路线
先研究 Espressif 官方 ESP-Brookesia，再研究 ESP32S3_AmoledOS 的 Control Centre 实现。

这里有个重要区别：ESP-Brookesia 已经发展成完整的 AIoT 人机交互开发框架，当前仓库还包含 GUI、Runtime、System、App Store 等组件；不是简单的 LVGL Demo。

GitHub
+1

官方仓库：espressif/esp-brookesia

官方文档：ESP-Brookesia 中文文档

另外，注意 ESP-Brookesia 不同版本对 ESP-IDF 的要求不同，当前 master 和旧版示例不能直接混用。

GitHub
+1

我还想确认一个关键点：

你最终想做的是不是一台类似下面这样的设备？

3.5～5 英寸彩色触摸屏。

开机进入完整桌面。

有状态栏、下拉通知中心、快捷控制中心。

可以安装或开发多个 App。

UI 有 iOS 那种流畅的转场和动画。

如果是，我建议直接以「ESP32-S3 微型手机 OS」为目标，而不是从普通智能手表 UI 改造。

在详细调查一下，并给出开源项目参考的仓库

Worked for 2m 10s
ESP32-S3 手机 OS 风格 UI：开源项目深度调查
我把筛选重点放在了真正有操作系统 Shell 结构的项目，而不是只展示几个漂亮 LVGL 控件的 Demo。

目前有一个重要发现：ESP32-S3 上已经有开源项目实现了桌面、状态栏、通知中心、下拉快捷控制、应用管理和窗口切换这一整套交互。

其中最值得关注的有三个：

FlxOS：功能描述最接近完整桌面 OS。

ESP-Brookesia：乐鑫官方的 AIoT 系统框架，适合做长期产品。

ESP32S3_AmoledOS：实际硬件上实现了比较完整的手表式系统交互。

另外，我会把“网页模拟器上能展示”和“已经在 ESP32-S3 真机运行”分开评价。这一点很重要：漂亮的模拟效果不代表已经完成了硬件适配。

一、第一梯队：完整 OS Shell 项目
1. FlxOS —— 最接近你描述的手机桌面系统
功能匹配度最高
硬件成熟度待验证
ESP32-PARTNER - 立创开源硬件平台

GitHub： flxos-labs/flxos

它的 README 明确列出了：

功能

实现情况

桌面 Launcher

有

顶部状态栏

有

通知中心

有

Quick Access Panel

有

手势导航

有

窗口管理器

有

多窗口布局

有

应用 Manifest

有

Intent 路由

有

服务生命周期管理

有

它还有一个值得注意的特点：支持多窗口、应用清单、MIME Handler、URL Scheme，不只是把几个页面堆在一起。

GitHub
+1

技术信息：

ESP-IDF 6.0.2。

LVGL 图形界面。

C++ 应用框架。

YAML 硬件配置。

支持 ESP32、ESP32-S2、S3、C3、C6、H2、P4。

AGPL-3.0 许可证。

构建方式：

git clone --recurse-submodules https://github.com/flxos-labs/flxos.git
cd flxos

python flxos.py list
python flxos.py select esp32s3-ili9341-xpt
python flxos.py build
python flxos.py flash --port COM3

特别提醒：仓库提供网页交互模拟器，但 README 明确说明模拟器只是 UI 演示，不是真正运行在微控制器上的完整 OS。仓库目前显示 5 Stars，因此我会把它列为很值得研究的早期项目，而不是已经充分验证的成熟产品。

GitHub
+1

模拟器：FlxOS Web Simulator

我的评价： 如果你最关心 Android 风格的桌面、状态栏、快捷面板、通知和多窗口，第一站就看它。

2. ESP-Brookesia —— 乐鑫官方手机 UI 系统
官方维护 · ESP32-S3-BOX-3 有现成示例
乐鑫开源EchoEar 喵伴智能 AI 机器人，可接入豆包、DeepSeek、Qwen 3、文心一言-CSDN博客

GitHub： espressif/esp-brookesia

这是我认为最值得作为正式项目基础的框架。

它不是普通 LVGL Demo，而是完整的分层 HMI 开发框架。

当前架构：

模块

作用

HAL

屏幕、触摸、外设硬件抽象

Service

Wi-Fi、蓝牙、音频、存储等服务

GUI

GUI 渲染和控件

Runtime

应用运行时

System Core

应用生命周期、存储、权限

System Super

桌面、Launcher、状态栏、系统浮层

App

设置、文件管理、应用商店

它支持 JSON 驱动的 UI、LVGL 后端、多运行时应用，以及可扩展的系统 Shell。

GitHub
+2

但有一个重要限制：

我专门查了它最新的 Shell 和 Overlay 文档。

目前包括：

Home Dashboard。

App Launcher。

Notifications 页面。

顶部状态栏。

底部上滑返回手势。

系统键盘、消息对话框和模态窗口。

启动动画和 App 打开动画。

它的状态栏目前实际只有 Wi-Fi 图标和时钟，并没有内置 Android 式下拉快捷控制中心。Notifications 也是 Shell 页面，不等于通知下拉面板。

— ESP-Brookesia 编程指南 latest 文档
+2

这个差异不妨碍它成为一个很好的系统底座，因为它已经有独立的 Overlay 层，可以在这里扩展下拉控制中心。

特别值得注意：它直接支持 ESP32-S3-BOX-3。

ESP32-S3-BOX-3 Next-Gen Open-Source AIoT Kit - Espressif Systems | Mouser

官方提供了现成的 phone_s3_box_3 示例：

屏幕分辨率：320 × 240。

官方支持 ESP-IDF 5.1 及以上分支。

示例运行日志显示 LVGL 已启动、触摸驱动已初始化。

示例提供真实开发板运行动画和视频。

示例版本固定为 ESP-Brookesia 0.5.0。


Example phone_s3_box_3 • ESP Component Registry
+1
参考入口：

ESP32-S3-BOX-3 官方 Phone 示例

Shell 源码架构说明

Overlay 源码架构说明

我的评价： 如果最终准备使用 ESP32-S3-BOX-3，我会首先烧录这个官方示例，再在 Shell Overlay 上实现类似 MIUI / HyperOS 的下拉控制中心。

3. ESP32S3_AmoledOS —— 下拉控制中心实现最值得参考
已在真实 ESP32-S3 硬件运行
Review: DM76 Smartwatch | Smartwatch Central

GitHub： charliejgallo/ESP32S3_AmoledOS

这是我目前找到的与你提出的「顶部下滑，展开快捷功能」最直接对应的项目。

它实现了：

功能

具体内容

快捷控制中心

从表盘向下滑动

快捷开关

Wi-Fi、蓝牙、手电筒、常亮、省电、勿扰

亮度

滑动调节

音量

滑动调节

媒体控制

上一曲、播放/暂停、下一曲

系统设置

独立分类页面

桌面

列表、网格、蜂窝布局

文件管理

Web Portal 和 SD 卡应用管理

App 扩展

动态加载 .so 模块

这里有一个很有意思的性能数据：作者报告控制中心打开耗时低于 60ms。

GitHub
+1

工程方面尤其值得研究：

它使用 ESP-IDF + LVGL 9，而不是简单地把所有代码写在一个 UI 文件里。

ESP32S3_AmoledOS/
├── apps/             # 动态应用
├── components/       # 系统服务和基础组件
├── docs/             # 开发文档
├── faces/            # 表盘模块
├── main/             # 系统入口
├── sim/              # 桌面模拟器
├── store/            # 应用商店资源
└── tools/            # 工具脚本
其硬件目标非常明确：

Waveshare ESP32-S3-Touch-AMOLED-1.8。

ESP32-S3R8，双核 240MHz。

16MB Flash。

8MB PSRAM。

368 × 448 AMOLED。

需要特别注意：作者明确说明，实际测量和真机测试主要针对该开发板 V2；V1 的兼容性尚未得到充分验证。

GitHub
+1

许可证：MIT。

我的评价： 它适合研究下拉动画、快捷开关、媒体控制、桌面启动器，以及如何让 LVGL 页面过渡保持流畅。虽然是手表形态，但这些系统组件完全可以借鉴到更大的触摸屏设备。

二、其他值得参考的系统级 UI 工程
4. ESP32-UI —— 手机式导航、多任务框架
WAVE-32790, ESP32-S3 1.83inch Touch Display Development Board, 3.7V Lithium Battery Included, Onboard Audio Codec Chip, Built-in Microphones And Speaker

仓库： shiyuchen-2000/ESP32-UI

中文 README，代码结构比较清楚，适合研究手机式交互。

核心功能：

Desktop 桌面。

App 注册表。

App 生命周期管理。

多任务切换器。

左右边缘返回手势。

底部上滑返回桌面。

上滑停顿进入多任务。

主题、字体管理。

屏幕旋转。

它的一个特点是新增 App 不需要修改导航 Shell，只需要在应用注册表中添加一项。

GitHub
+1

硬件和技术：

配置

参数

开发板

Waveshare ESP32-S3-Touch-LCD-1.85B

屏幕

360 × 360

Flash

16MB

PSRAM

8MB

LVGL

9.3

ESP-IDF

6.1

许可证

MIT

它没有实现独立的通知下拉栏和快捷控制中心，但它的 Shell、应用生命周期、多任务卡片非常值得研究。

5. Smartwatch-ESP32 —— 手势、快捷面板和流畅动画
仓库： muki01/Smartwatch-ESP32

这是一个很适合研究 LVGL 9 性能优化的开源固件。

交互包括：

手势

功能

向上滑

App Launcher

向下滑

Quick Settings

向右滑

Notifications

向左滑

信息卡片

长按

表盘设置

它尤其值得看的不是功能数量，而是渲染优化：

页面切换使用截图快照动画。

Launcher 预先渲染为一张图片。

LVGL 核心循环放在一个任务执行。

热门绘图函数放入 IRAM。

绘图缓冲放在内部 DMA RAM。

PSRAM 负责较大的堆、任务栈等资源。

作者针对 368 × 448、16 位色彩的屏幕解释了这些优化方法。

GitHub
+1

它使用 MIT 许可证，目标同样是 Waveshare 1.8 英寸 AMOLED。

6. ThistleOS —— 真正偏操作系统方向的 Rust 项目
Beta · 架构研究价值高
GitHub： wan0net/thistle-os

这个项目与普通 LVGL 系统有本质区别：它试图构建一个真正独立的 ESP32 OS。

主要架构：

ThistleOS
├── Recovery OS
├── Kernel (Rust)
│   ├── Scheduler
│   ├── VFS
│   ├── Display Server
│   ├── HAL
│   ├── IPC
│   └── Security
├── Window Manager
│   ├── Status Bar
│   ├── Launcher
│   └── Theme Engine
├── Drivers
└── Applications
    ├── Messenger
    ├── Reader
    ├── Navigator
    ├── Settings
    └── App Store
主要特点：

Rust 编写核心内核。

ELF 动态应用加载。

驱动程序动态加载。

硬件抽象层。

窗口管理器可替换。

支持 ESP32-S3 等多个芯片平台。

应用商店及 OTA 更新。

但需要注意：这是 Beta 项目，主要目标硬件是 LilyGo T-Deck Pro；其 README 也明确列出显示服务启动、应用迁移等仍在进行中的工作。它没有明确实现你要的手机式下拉快捷中心。

GitHub
+1

我的评价： 如果你想研究如何把 ESP32-S3 做成真正拥有内核、应用管理、驱动管理的设备操作系统，这个项目很有价值。但不建议作为第一套 UI 工程直接移植。

7. esp32s3-lvgl-terminal —— 丰富应用 UI 的参考
ESP32-S3 4.3寸 LCD 智能语音触控屏开发板  800 × 480 分辨率 五点触摸 双 MIC 阵列 支持 2.4GHz Wi-Fi 和 BLE 5

GitHub： esp32s3-lvgl-terminal.idf

这是一个更偏应用层的项目。

内置：

桌面与应用入口。

天气。

音乐播放器。

小智 AI 语音对话。

串口终端。

日历。

2048、植物大战僵尸等小游戏。

使用 ESP-IDF、LVGL、FreeRTOS，配有 SquareLine Studio 设计文件。它的硬件方案是 ESP32-S3 N16R8、320 × 240 ST7789 屏幕。

GitHub

我的评价： 用来参考具体 App 的界面设计、音频、网络、资源组织很合适，但它没有完整的 OS Shell、通知中心和全局下拉控制中心。

三、全部项目横向对比
这次筛选下来，我认为下面这张表最有参考意义。

项目

手机式桌面

固定状态栏

下拉控制中心

通知

多任务

真机验证

FlxOS






未充分验证

ESP-Brookesia



需扩展

有页面



AmoledOS


手表形态



应用模块管理


Smartwatch-ESP32


手表形态



页面管理


ESP32-UI


桌面信息指示

未实现

未实现



ThistleOS



未实现

未确认

应用/窗口架构

Beta

LVGL Terminal

普通桌面

非系统级

未实现

未实现

普通页面


这里的「真机验证」指项目文档是否提供了相应硬件运行证据，并不意味着我已经亲自烧录测试。尤其是 FlxOS，其官方 README 明确区分了浏览器模拟器和真实硬件运行。

GitHub
+6

四、真正实现“像手机一样丝滑”，关键在渲染架构
这里有个值得特别研究的地方：为什么有的 ESP32-S3 项目只有 240MHz，却可以呈现接近手机系统的动画效果？

以 AmoledOS 和 Smartwatch-ESP32 的实现为例，可以总结出几个关键技术。

1. 页面转场不要每一帧重新绘制完整 UI
可以采用截图动画：

Xiaomi Community

页面 A

OnePlus OxygenOS 11 (Android 11): Release date, eligible phones, new features, and more! | Android Central

页面 B

生成页面快照

动画期间只移动两张 Bitmap

不再重复计算所有控件、布局和绘制指令

对于 ESP32-S3，这是非常实用的方案。

2. 内存应该这样分配
内存

主要用途

内部 SRAM

DMA 绘图缓冲、实时数据

PSRAM

图片、快照、字体、UI 堆

Flash

程序、图标、字体资源

SD 卡

动态应用和大型资源

需要特别注意：DMA 缓冲不要简单地全部放进 PSRAM，实际传输性能需要根据 LCD 接口、DMA 能力和缓冲策略优化。

Smartwatch-ESP32 使用内部 DMA RAM、IRAM 热点函数和 PSRAM 堆，就是很好的参考。

GitHub

3. 下拉控制中心应该采用 Overlay
这是我认为最重要的架构设计。

不要把下拉菜单设计成一个普通 App，也不要切换当前页面。

正确的设计应该是：

Display
│
├── SystemTop
│   ├── StatusBar
│   ├── NotificationCenter
│   └── QuickControlPanel
│
├── AppTop
│   └── Dialog / Popup
│
├── AppDefault
│   └── Current Application
│
└── SystemBottom
    └── Background
顶部下滑时：

监听屏幕顶部的触摸手势。

记录手指移动距离。

控制 Overlay 面板的位置和透明度。

背后 App 保持原状，不销毁。

手指松开后根据距离和速度决定展开或收起。

ESP-Brookesia 的 Overlay 本身就采用独立的顶层 Stack，可以作为这个设计的基础。

— ESP-Brookesia 编程指南 latest 文档

五、如果是我的项目，我会如何选择？
综合系统完整程度、可移植性、真机验证和代码架构，我的选择如下：

正式产品基础首选
ESP-Brookesia

官方框架，系统层次清晰，有应用生命周期、Shell、Overlay，且有 ESP32-S3-BOX-3 现成示例。

查看仓库
交互效果首选
ESP32S3_AmoledOS

研究快捷控制中心、手势动画、应用启动器和页面切换。

查看仓库
手机导航架构参考
ESP32-UI

研究应用注册、手势导航、多任务状态管理。

查看仓库
完整 OS 架构参考
FlxOS / ThistleOS

研究窗口管理器、驱动抽象、应用加载、系统服务。
FlxOS · ThistleOS

注意，表中的多任务需要区别对待：应用状态保留、任务切换卡片和真正的并行进程隔离是三件不同的事。ESP32 上这些项目并不都具备 Android 那种完整进程模型。另外 FlxOS 使用 AGPL-3.0，商业闭源使用前应评估许可证要求；ESP-Brookesia 使用 Apache-2.0，AmoledOS 和 ESP32-UI 使用 MIT。

六、针对 ESP32-S3-BOX-3 的实际落地方案
结合你之前关注的 ESP32-S3-BOX-3，我建议第一步不要急着自己写 UI 框架。

先运行官方 Phone 示例：

idf.py create-project-from-example "espressif/esp-brookesia=0.5.0:phone_s3_box_3"

进入生成的工程目录：

idf.py set-target esp32s3
idf.py build
idf.py -p COM5 flash monitor

这个示例对应 ESP-Brookesia 0.5.0，组件注册表说明支持 ESP-IDF 5.1 及以上。注意不要把这份旧版本示例代码和当前 master 的新 Shell 接口混用。

Example phone_s3_box_3 • ESP Component Registry
+1

随后按下面的顺序开发：

阶段

开发内容

1

手机风格桌面、App Launcher

2

顶部 StatusBar

3

顶部下滑 Quick Control Panel

4

Wi-Fi、蓝牙、亮度快捷控制

5

Notification Center

6

最近任务、多任务切换

7

页面转场、毛玻璃、阴影和动画

8

动态 App 注册和系统设置

最终目标效果：

iOS 18 rende iPhone più personale, potente e intelligente che mai - Apple (IT)

How To Turn On Dark Mode In iOS | Ubergizmo

大屏定制+小组件复兴，Android 12 正式版亮点导览 | 极客公园

我建议把它定义为一个独立的 ESP32-S3 Mini OS 项目，而不是普通智能终端。

这样可以先做好系统 Shell 和 Overlay，再逐步扩展各种 App。既能获得手机 OS 的交互效果，也不会把业务逻辑和底层显示驱动混在一起。





