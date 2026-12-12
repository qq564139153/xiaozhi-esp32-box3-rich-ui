# 11 设备调试工具链

> 本文件说明**怎么在本项目的真机上做验证**，以及为什么这些脚本放在仓库里。
> 进度以 [`08-progress.md`](08-progress.md) 为准，UI 目标以 [`02-ui-spec.md`](02-ui-spec.md) 为准；
> 本文件只回答一个问题：**改完之后，怎么在没有人守着设备的情况下证明它真的对**。

## 0. 为什么这些脚本要入库

这台设备是 320×240 触摸屏 + GT911（内部 I2C），**没有键盘、没有 shell**。一次 UI 改动要在真机上验证，需要四件事同时成立：

1. 烧录的是刚编出来的固件（而不是上一次的）；
2. 能看到串口日志（崩溃、LVGL 断言、状态机跳转都在这里）；
3. 能看到屏幕（布局对不对，只有截图能回答）；
4. 能**触发手势**（下拉面板、点击按钮），否则每一轮都得等人来点屏幕。

前三条手工可做但极慢；第四条如果没有接口，就只能等人。所以本仓库提供了三个脚本和两个设备端点，把「改代码 → 验证」压缩成一条命令。

| 资产 | 位置 | 复用价值 |
| --- | --- | --- |
| 烧录 + 取证 | [`scripts/flash-and-capture.ps1`](../../scripts/flash-and-capture.ps1) | 任意 ESP-IDF 项目可用（只依赖 `idf.py` 和 HTTP 截图） |
| 手势注入 | [`scripts/inject-gesture.ps1`](../../scripts/inject-gesture.ps1) | 需要设备侧 `/touch` 端点，本仓库已实现 |
| 截图 | [`scripts/capture-snapshot.ps1`](../../scripts/capture-snapshot.ps1) | 只依赖 `/snapshot.jpg` |
| 布局量测 | [`scripts/verify-weather-card.py`](../../scripts/verify-weather-card.py) | 「看起来没居中」时先量再改，见下 |
| 图标墨迹盒 | [`scripts/verify-weather-icon.py`](../../scripts/verify-weather-icon.py) | 矢量图元对齐前算清真实墨迹范围 |
| 电池槽墨迹 | [`scripts/verify-battery-slots.py`](../../scripts/verify-battery-slots.py) | 断言「两处电池图标都不出现」，见下 |
| 字体生成 | [`scripts/gen-rich-ui-fonts.ps1`](../../scripts/gen-rich-ui-fonts.ps1) | 本项目专用（字形从源码自动收集） |

### 「不居中 / 偏移」：先量，再改

布局问题靠肉眼调坐标会来回烧录很多轮。这个脚本对一张 `/snapshot.jpg` 帧做像素统计：
先按描边色找出卡片边框上下行，再统计卡内每行墨迹距上/下边的像素数。

```powershell
python scripts/verify-weather-card.py tmp/captures/card-head-ambient-182450-1.jpg
```

```text
card border rows: top=34 bottom=217 h=184
  ink abs  51.. 79  top margin  17  bottom margin 138
  ...
top margin=17px  bottom margin=17px  imbalance=0px
BALANCED
gaps between bands: [11, 8, 19, 8, 9]
```

判据：`|上余量 − 下余量| ≤ 3 px` 即为居中；`gaps` 用来确认分组间隔是否生效。
同一脚本也能对**修复前**的旧帧跑，直接给出「差 29 px」这种可引用的数字
（`tmp/captures/burst-6.jpg` → `imbalance=29px NOT BALANCED`）。

> **量错对象会得到自信的假结论**：脚本按描边色在 `x=197..306` 找卡片，
> 量到的可能是任何落在该列带的东西。实测踩过一次——下拉面板开着时，
> 它量到的是面板里的控件（高 80 px），于是报出 `NOT BALANCED`，
> 看起来像布局回归，其实是场景不对。
> 因此脚本会校验卡高是否为 184 px，不符就**报错退出、不给判定**。
> 抓帧前先确认 `/state` 的 `scene=ambient` 且 `quick_panel_open=false`。

### 矢量图元：算清墨迹盒再对齐

用 `lv_obj` 拼出来的图标，画在方形画布上但墨迹只占一段。**不要手算**——
用脚本按源码里的整数算式直接得出每个部件的并集：

```powershell
python scripts/verify-weather-icon.py 56
```

```text
  kSunny           ink x   7.. 29 y   5.. 27   trimmed  22 x  22
  kCloudy          ink x   8.. 41 y  21.. 41   trimmed  33 x  20
  ...
  kPartlyCloudy    ink x   7.. 41 y   5.. 41   trimmed  34 x  36
tallest trimmed height = 36
```

本项目的天气卡图标槽位就靠这个数定高：手算时以为最高的是雨（30），
实算才发现是**多云 36**（太阳 + 云叠放），槽位取小了会被父容器裁掉。

> 注意：`scripts/verify-weather-icon.py` 里的算式是 `weather_icon.cc` 的**镜像**，
> 改了 `DrawXxx()` 的坐标必须同步改脚本，否则它会给出过期答案。

### 「这个图标该不该出现」：按区域量墨迹

`/state` 能报告 LVGL 对象的隐藏标志，但报告不了**屏幕上实际画出了什么**。
`scripts/verify-battery-slots.py` 补上这一环：对一帧 `/snapshot.jpg` 的若干固定区域
统计墨迹像素数，退出码 0 = 符合预期，1 = 有槽位不符合。

```powershell
python scripts/verify-battery-slots.py tmp/captures/panel-final-open.jpg
```

```text
frame                                   bar2nd  barRight  panelWifi  panelBatt
panel-final-open.jpg                         0         0        109          0
```

四列的判读：

| 列 | 区域 | 含义 |
| --- | --- | --- |
| `bar2nd` | 状态栏 x 240..282 | **无电池时必须为 0**；有电池时这里是音量图标 |
| `barRight` | 状态栏 x 286..320 | 电池，或无电池时的音量图标（两种情况都非 0） |
| `panelWifi` | 面板表头 x 206..236 | **对照组**：非 0 说明面板确实展开了 |
| `panelBatt` | 面板表头 x 238..268 | 面板电池槽，必须为 0 |

两个容易量错的地方：

- **不要把 `barRight` 当电池槽断言**。无电池时音量图标会右移到 `-10`，正好落进这个区域，
  墨迹数（约 102 px）看起来像「电池还在」。
- **面板没展开时 `panelBatt` 为 0 没有意义**。脚本因此只在 `panelWifi > 0`
  （面板确实展开）时才对 `panelBatt` 下结论。

同一个脚本对修复前的旧帧跑会直接报 FAIL：

```text
live-quick-panel.jpg                         0         0        109        150
FAIL: live-quick-panel.jpg: 面板电池槽有墨迹 150px（应为空）
```

## 当你需要人配合时：用喇叭叫人

有些验证必须有人在设备旁（拔插电池、看某个瞬间状态）。如果操作者已经离开电脑，
串口日志再多也没用。`/notify` 端点会让设备用喇叭发声：

```powershell
# 默认：响亮的语音提示，重复 3 次
Invoke-RestMethod "http://<ip>:8080/notify?repeat=3"

# 短促提示音（较轻）
Invoke-RestMethod "http://<ip>:8080/notify?sound=exclamation&repeat=5"

# 完全静音，只用于测试端点是否可达
Invoke-RestMethod "http://<ip>:8080/notify?repeat=0"
```

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `repeat` | 1 | 重复次数，0–10；0 表示不播放 |
| `sound` | `welcome` | `welcome`（响亮语音）/ `exclamation`（短音）/ `popup`（轻提示） |

实现细节：通过 `Application::Schedule()` 投递到主任务，**不能**在 HTTP 服务任务里直接调用
`PlaySound()`，因为音频服务不是线程安全的。播放日志会打在串口：`Notify: playing chime N/M`。

> 提示：如果设备在对话中，语音链路可能占用音频输出，提示音会被压住。这时先让对话结束
> 再调用 `/notify`。

## 一条命令：烧录并取证

```powershell
pwsh -File scripts/flash-and-capture.ps1 -Port COM4 -Frames 4 -Tag my-change
```

它依次做五件事，任何一步失败都会明确报出来：

1. **打印固件身份**：`build/xiaozhi.bin` 的大小、mtime、SHA256，写进 `tmp/logs/<tag>-firmware.txt`。
   这是为了能回答「屏幕上看到的是哪份源码」——之前就踩过「改了没烧」的坑。
2. **烧录**：`idf.py -p <port> flash`，完整输出存 `tmp/logs/<tag>-flash.txt`。
3. **抓串口**：直接开 `System.IO.Ports.SerialPort` 读，**不用 `idf.py monitor`**（它是交互式的，脚本里会卡住）。
   同时扫描崩溃标记：`Guru Meditation`、`assert failed`、`abort()`、`Stack canary`。
4. **自动找 IP**：先从串口日志里正则抓 IP，找不到再扫 ARP 表的 8080 端口。
5. **抓图**：写 `tmp/captures/<tag>-NN.jpg`。

常用参数：

```powershell
# 只重新抓图，不烧录
pwsh -File scripts/flash-and-capture.ps1 -NoFlash -Frames 2 -Tag recheck

# 指定 IP，跳过自动发现
pwsh -File scripts/flash-and-capture.ps1 -Ip 192.168.31.59 -NoFlash
```

## 2. 设备侧的验证端点

全部端点**只在富 UI 构建里编译**，实现见 [`main/standby/snapshot_server.cc`](../../main/standby/snapshot_server.cc)。

| 端点 | 用途 |
| --- | --- |
| `GET /snapshot.jpg` | 当前帧缓冲 JPEG，判断布局的唯一可靠来源 |
| `POST /touch` | 注入手势，走真实 LVGL 输入路径 |
| `GET /state` | UI 状态 JSON，把「看起来对不对」变成可断言的值 |
| `GET /adc` | 候选 ADC 引脚毫伏值，用于实证定位电池分压 |
| `GET /notify` | 用喇叭叫人（见上一节） |

### `GET /snapshot.jpg`

返回当前帧缓冲的 JPEG。代码坐标对了不代表屏幕上对了（字体行高、LVGL 缩放、层级都会改变结果）。

### `POST /touch` —— 手势注入

```jsonc
{
  "action": "swipe-down",      // 仅用于回显，便于对照日志
  "points": [[160,8],[160,40],[160,80],[160,150]],
  "delay_ms": 25,              // 每点之间的间隔
  "hold_ms": 60                // 最后一点保持多久再抬起
}
```

固件把它变成一个**独立的 LVGL 输入设备**（`lv_indev_create` + 自定义 `read_cb`），按 `points` 逐个吐出按下/移动/抬起。因此手势走的是**和手指完全相同的代码路径**，不是绕过 UI 直接调函数。

> 关键实现细节：注入序列期间**不能持有显示锁**。第一版在等待手势完成时一直持锁，而 LVGL 任务正是要拿锁才能消费触点，于是每次注入都超时、`pressed=0`。锁只在设置参数时持有，等待阶段释放。

### `GET /state` —— 当前 UI 状态

返回 JSON，用来断言行为而不是靠肉眼看图：

```json
{
  "scene": "standby",
  "quick_panel_open": true,
  "quick_panel_y": 0,
  "quick_panel_h": 205,
  "avatar_head": [19,18,104,93],
  "pulse_ring": [14,13,114,103],
  "pulse_ring_radius": 32,
  "time_valid": true,
  "weather_valid": true,
  "weather": "毛毛雨 22C 65%",
  "emotion": "laughing",
  "brightness": 86,
  "volume": 90,
  "battery": {"valid":false,"level":-1,"charging":false,
              "slot_hidden":true,"panel_slot_visible":false},
  "free_heap": 12577527
}
```

几何字段是**专门为定位布局缺陷加的**：截图只能看出「框是歪的」，
`avatar_head` 与 `pulse_ring` 的中心一算就知道差几像素（实测两者都是 `(71, 64.5)`）。

`battery` 里的 `slot_hidden` 与 `panel_slot_visible` 取自 LVGL 对象的真实隐藏标志，
用来断言「状态栏和下拉面板对同一个事实给出相同画面」。
无电池的板子上两者应为 `true` / `false`；有电量计时两者应同时为 `false` / `true`。
见 [`08-progress.md`](08-progress.md) §5.6。

### `GET /adc` —— 电池分压探测

```json
{"adc":"GPIO10=1008mV,pack=4032mV,level=81,state=discharging,valid=1"}
```

字段：`GPIO10` 是分压脚毫伏，`pack` 是乘以分压比后的电池电压，`level` 是电量，
`state` 是走势推断出的状态（`charging` / `full` / `discharging` / `unknown`）。
**用万用表量电池，与 `pack` 对照即可校准 `kDividerRatio`。**

> 旧版本这里返回 `GPIO1=…,GPIO3=…`，那是把 GPIO 号当 ADC 通道号的错读（实为 GPIO2 / GPIO4），
> 不要据此判断电池，见 [`13-hardware-and-base.md`](13-hardware-and-base.md) §2.2。
> 同理，`scripts/verify-battery-slots.py` 断言的是「无电池」场景，装了底座电池的设备上
> 它会按设计报 FAIL。

## 3. 手势脚本

```powershell
# 从状态栏下滑，打开快捷面板，并截图
pwsh -File scripts/inject-gesture.ps1 -Action swipe-down -Capture panel-open

# 从音量滑块位置（y=172）上滑，验证「从控件上起手也能收起面板」
pwsh -File scripts/inject-gesture.ps1 -Action swipe-up -X 160 -FromY 172 -ToY 10

# 点按指定坐标
pwsh -File scripts/inject-gesture.ps1 -Action tap -X 70 -Y 95
```

不带 `-Ip` 时会自动从最新的 `tmp/logs/*-serial.txt` 里读地址。

## 4. 字体：不要手写字形表

```powershell
pwsh -File scripts/gen-rich-ui-fonts.ps1
```

它会**扫描源码自动收集**所有会出现在屏幕上的 CJK 字符（`main/display/rich_ui/`、`main/standby/`、`main/assets/lang_config.h`），再生成三个字体：

| 文件 | 内容 | 用途 |
| --- | --- | --- |
| `rich_ui_font_16.c` | CJK + ASCII，16 px | 所有静态中文标签 |
| `rich_ui_font_12.c` | CJK + ASCII，12 px | 提示、快捷面板小字 |
| `rich_ui_font_clock_48.c` | Montserrat，仅 `0-9:` | 环境模式大时钟 |
| `rich_ui_font_clock_28.c` | Montserrat，数字 + `°C.-/ ` | 温度、激活码 |

为什么必须自动收集：早先手写字形表，加了「嗨，我在」之后「嗨」没进表，实机上渲染成**空白**，而构建完全通过。自动收集后字形数从 263 涨到 295，缺失字符当场消失。

时钟字体只收数字和几个符号，48 px 从 241 KB 降到 32 KB。

## 5. 临时文件规则

所有产物落在 `tmp/`（已在 `.gitignore`），**不要写 `%TEMP%`**：

```
tmp/
  captures/   实机截图（<tag>-NN.jpg）
  logs/       串口、烧录、固件身份（<tag>-serial.txt 等）
  fontgen/    字体生成的中间产物
  grep-results/
```

只有能证明具体缺陷的帧才提升到 `docs/rich-ui/mockups/actual/`，并起可读名字。

## 6. 调试实录：这一轮踩过的坑

保留这些是因为它们**看起来都像 UI bug，实际都不是**，下次会再踩。

| 现象 | 真实根因 | 定位方式 |
| --- | --- | --- |
| 注入手势总是 `pressed=0`，但日志显示触点被消费 | 注入时持有显示锁，LVGL 任务拿不到锁，无法调用 `read_cb` | 加 `ESP_LOGI` 打印 `pressed`，对照「Injected ... pressed=0」 |
| 下滑能打开面板，但同时触发了一次对话 | 手势结束的抬起被当成点击，冒泡到场景的点击处理 | `/state` 显示 `scene` 从 standby 变成 listening |
| 面板 `open=true` 但屏幕上看不见 | 场景切换把当前视图提到最前，把面板埋了 | 截图 + `/state` 的 `quick_panel_y=0` 矛盾 |
| 从滑块上滑，亮度/音量被改掉 | LVGL 滑块吞掉按压，垂直拖动被解释成改值 | 串口日志里第二次上滑**完全没有 gesture 事件** |
| 面板高度 168 时底部提示压在滑块上 | 布局总高超出面板高度 | 截图，随后用 `/state` 的 `quick_panel_h` 核对 |
| 天气 `weather_valid:false` 且 TLS 握手失败 | 启动时系统时间还没同步，证书校验失败；60 s 后重试成功 | 串口日志时间戳，`/state` 复查 |
| **每来一句聊天文字，整屏闪一次** | `SetChatMessage()` 调了 `ApplyScene()`，后者包含 180 ms 淡入（先把 `opa` 设为 0） | 连续抓 8 帧看文件大小：正常 11–13 KB，闪烁时骤降到 4 KB |
| 点人物后屏幕整片空白 | `FadeInScene()` 在旧动画未结束时又启动新动画，视图卡在低透明度 | 截图全空 + `/state` 显示 scene 正常，说明是渲染层不是状态层 |
| 面板能下滑打开、却无法上滑收起 | 按压起点在滑块上，滑块吞掉了整个事件序列 | 串口日志对比：从状态栏上滑有 `code=1/2/11`，从滑块上滑**一条都没有** |
| 眉毛方向在真机上与推断相反 | LVGL `transform_rotation` 的符号在两次尝试中都与直觉相反 | 只能靠截图逐次核对；最终改用高度/长度/位移表达情绪，不用旋转 |
| **滑块拖不动** | 为了「从控件区上滑也能收起面板」，把滑块设成了不可点击，面板又没真正接管指针 | 用户反馈 + `/state` 的 `brightness` 在拖动后不变 |
| **关夜灯后亮度回不到原值** | 关闭时调用 `ReadBrightness()`，读到的是已压暗的值 | `/state`：100 → 20 → 仍是 20 |
| 天气关闭组合编译失败 | `RICH_UI_WEATHER_CITY` 依赖 `RICH_UI_WEATHER_ENABLE`，关掉后宏消失 | 构建矩阵一跑就暴露；`error: 'CONFIG_RICH_UI_WEATHER_CITY' was not declared` |
| 改了 Kconfig 但行为没变 | 只改了 `sdkconfig`，没重新生成 `sdkconfig.h` | `build/config/sdkconfig.h` 里搜不到新宏 |
| **P4 修过后对话仍整屏闪** | `ApplyScene()` 在同一视图内切换（listening/thinking/speaking）也无条件淡入 | 注入点击走完一轮对话，`sample-frames.ps1` 看帧大小是否出现 4 KB 骤降 |

### 6.1 一条可复用的判据：用帧大小发现闪烁

> 现成脚本：`pwsh -File scripts/sample-frames.ps1 -Ip <ip> -Tap -Count 16`，
> 会注入一次点击并同时打印 `scene` 与每帧字节数（帧存 `tmp/captures/<tag>/`）。

「屏幕一闪一闪」这种主观描述很难复现，但有一个客观指标：**连续抓帧的文件大小**。
正常待机帧约 11–13 KB；一旦某帧整屏被淡入成黑色，JPEG 会骤降到 3–4 KB。

```powershell
for ($i=1; $i -le 8; $i++) {
  Start-Sleep -Milliseconds 450
  Invoke-WebRequest -Uri "http://<ip>:8080/snapshot.jpg" -OutFile "tmp\captures\flick-$i.jpg"
}
Get-ChildItem tmp\captures\flick-*.jpg | Select-Object Name,Length
```

大小出现「正常 → 骤降 → 正常」的锯齿，就是整屏重绘/淡入的证据。

### 6.2 一条可复用的判据：`/state` 与截图矛盾时，问题在渲染层

当 `/state` 说 `quick_panel_open:true` 而截图上根本看不到面板时，不需要再猜状态机——
状态是对的，错的是**层级或透明度**。这两个字段（`quick_panel_y`、`quick_panel_h`）
就是为此加的。

## 7. 新增 UI 时的验证清单

改完一处 UI，至少跑完这四步再算完成：

1. `idf.py build` 通过（不是「应该能过」）。
2. `flash-and-capture.ps1` 烧录成功，串口日志**无**崩溃标记。
3. `GET /state` 的字段与预期一致（比如点击静音后 `volume==0`，再点回来恢复原值）。
4. `GET /snapshot.jpg` 用 `read_image` 亲眼看过，并和 `02-ui-spec.md` 的坐标表对得上。

**只通过编译不等于硬件验证**——这条已经写进 `AGENTS.md`。
