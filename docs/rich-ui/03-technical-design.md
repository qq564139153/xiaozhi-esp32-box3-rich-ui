# 03 技术设计与实现方案

- 目标代码库：本仓库（`78/xiaozhi-esp32` 的 fork）
- 基线：`c2b74ab904fb51523f62ff3268f2f90f8482bc72`
- 上游版本：`PROJECT_VER=2.6.0`，Git describe `v2.6.0-55-gc2b74ab`；同步台账见根目录 `UPSTREAM.md`
- SDK：ESP-IDF `release/v6.1`（最低 v6.0.1）
- GUI：LVGL 9.5 / `esp_lvgl_port` 2.9
- 板卡：`main/boards/espressif/esp32-s3-box-3`

---

## 1. 总体策略

### 1.1 不重写整个固件

小智的语音、协议、配网、激活、OTA、AEC 都是稳定资产。改造只做三件事：

1. **新增一个 Display 子类**：`RichUiDisplay : public SpiLcdDisplay`，完整接管屏幕，但复用上游的 LCD 初始化、LVGL 端口、锁和字体框架。
2. **新增一个 StandbyService**：负责时间、天气、空闲计时、环境模式切换。
3. **在 Application 的关键状态点注入场景事件**：只增加少量 `display->SetScene(...)` / `display->SetActivationInfo(...)` 调用，不改协议和音频。

### 1.2 为什么继承 `SpiLcdDisplay` 而不是从零写

- 板级 `EspBox3Board` 负责 SPI 总线、panel IO、ILI9341 面板和复位；`SpiLcdDisplay` 构造函数负责 `lv_init`、`esp_lvgl_port` 初始化、`lvgl_port_add_disp` 和开屏。
- `LcdDisplay` 提供 `Lock/Unlock`、主题、字体、`AddTextGlyphs` 等基础设施。
- 我们重写所有 UI 相关的虚函数（`SetupUI`、`SetStatus`、`SetEmotion`、`SetChatMessage`、`ShowNotification`、`UpdateStatusBar`、`SetTheme` 等），因此不会创建上游的默认控件树，也不会触发上游控件的空指针问题。

> 关键：`LcdDisplay::SetTheme()` 会直接解引用 `mute_label_` 等默认控件；因为富 UI 不创建这些控件，必须**重写 `SetTheme`**，绝不能再调用 `LcdDisplay::SetTheme`。只调用 `Display::SetTheme` 保存主题。

## 2. 现有代码锚点

| 文件 | 作用 | 改造方式 |
| --- | --- | --- |
| `main/application.cc/.h` | 主事件循环、设备状态机、协议回调 | 在状态切换、STT/TTS、网络事件处注入 UI 事件 |
| `main/device_state.h` | `DeviceState` 枚举 | 不改 |
| `main/display/display.h/.cc` | Display 抽象接口 | 增加场景、时间、天气、激活、升级、网络和回答活动状态虚函数（默认空实现） |
| `main/display/lcd_display.*` | 默认 LCD UI | 不改；由 `RichUiDisplay` 覆盖 |
| `main/display/lvgl_display/*` | LVGL 基础设施、主题、字体、动态字形 | 复用 |
| `main/boards/espressif/esp32-s3-box-3/esp_box3_board.cc` | BOX-3 板级初始化 | 条件实例化 `RichUiDisplay`；增加触摸初始化 |
| `main/boards/espressif/esp32-s3-box-3/config.h` | 引脚/屏幕参数 | 增加触摸 INT/复位说明 |
| `main/Kconfig.projbuild` | 板卡/UI 配置 | 增加富 UI 配置菜单 |
| `main/CMakeLists.txt` | 源文件/字体/板卡选择 | 条件加入新源文件；BOX-3 字体保持 |
| `main/boards/espressif/esp32-s3-box-3/config.json` / Kconfig | BOX-3 专属默认 | 仅富 UI 路径启用 Montserrat 字号；静态中文字体随富 UI 源文件编译 |
| `main/assets.cc` | assets 字体/表情加载 | 复用；`SetTextFont` 会触发 `SetTheme`，富 UI 处理 |

## 3. 目标架构

```
┌─────────────────────────────────────────────────────────────┐
│ Application (main task)                                      │
│  - DeviceStateMachine                                        │
│  - protocol callbacks (stt/tts/llm/alert)                    │
│  - network events                                            │
└───────────────┬───────────────────────────────┬─────────────┘
                │ SetScene / SetChatMessage      │ OnDeviceStateChanged
                ▼                               ▼
┌──────────────────────────────┐   ┌───────────────────────────┐
│ Display (abstract)           │   │ StandbyService            │
│  + SetScene(UiScene)         │   │  - 1s timer (clock)       │
│  + SetTimeInfo(UiTimeInfo)   │   │  - ambient timeout        │
│  + SetWeatherInfo(...)       │   │  - SNTP init              │
│  + SetActivationInfo(...)    │   │  - weather task           │
└───────────────┬──────────────┘   └────────────┬──────────────┘
                │                                │
                ▼                                ▼
┌─────────────────────────────────────────────────────────────┐
│ RichUiDisplay : SpiLcdDisplay                                │
│  - scene manager (main/ambient/system)                       │
│  - AvatarWidget (vector)                                     │
│  - WeatherIcon (vector)                                      │
│  - status bar / toast / chat bubbles                         │
│  - LVGL lock via DisplayLockGuard                            │
└─────────────────────────────────────────────────────────────┘
                ▲
                │ touch events (LVGL indev)
┌───────────────┴─────────────────────────────────────────────┐
│ Board / esp_lcd_touch_gt911 | tt21100 + esp_lvgl_port        │
└─────────────────────────────────────────────────────────────┘
```

## 4. 新增模块

### 4.1 `main/display/ui_types.h`

纯头文件，所有 Display/服务共用，不依赖 LVGL：

```cpp
#pragma once
#include <cstdint>
#include <string>

enum class UiScene : uint8_t {
    kBoot,
    kNetwork,
    kActivating,
    kStandbyActive,
    kStandbyAmbient,
    kConnecting,
    kListening,
    kThinking,
    kSpeaking,
    kNotifying,
    kUpgrading,
    kError,
    kAudioTesting,
};

enum class UiWeatherKind : uint8_t {
    kUnknown,
    kSunny,
    kPartlyCloudy,
    kCloudy,
    kFog,
    kDrizzle,
    kRain,
    kSnow,
    kThunder,
};

struct UiTimeInfo {
    bool valid = false;
    int year = 0;
    int month = 0;
    int day = 0;
    int weekday = 0;  // 0=Sunday
    int hour = 0;
    int minute = 0;
    int second = 0;
};

struct UiWeatherInfo {
    bool valid = false;
    bool is_day = true;
    int code = -1;
    UiWeatherKind kind = UiWeatherKind::kUnknown;
    float temperature = 0;
    float temperature_max = 0;
    float temperature_min = 0;
    float feels_like = 0;
    int humidity = 0;
    int precipitation_probability = 0;
    std::string city;
    std::string condition;
    std::string updated;  // "HH:MM"
};

struct UiActivationInfo {
    std::string code;
    std::string message;
};
```

### 4.2 `main/display/rich_ui/ui_theme.h`

集中颜色/尺寸/动画常量，避免散落魔法数。建议：

```cpp
#pragma once
#include <lvgl.h>

namespace richui {
constexpr uint32_t kBgDeep = 0x070A14;
constexpr uint32_t kBgTop = 0x101A2E;
constexpr uint32_t kPanel = 0x121A2B;
constexpr uint32_t kPanelStroke = 0x1E293B;
constexpr uint32_t kTextPrimary = 0xF8FAFC;
constexpr uint32_t kTextSecondary = 0x94A3B8;
constexpr uint32_t kTextTertiary = 0x64748B;
constexpr uint32_t kMint = 0x5EEAD4;
constexpr uint32_t kIndigo = 0x818CF8;
constexpr uint32_t kCoral = 0xFB7185;
constexpr uint32_t kAmber = 0xFBBF24;
constexpr int kStatusBarHeight = 26;
constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
}  // namespace richui
```

### 4.3 `main/display/rich_ui/avatar.h/.cc`

`AvatarWidget` 负责人物绘制和动画，不依赖 Application：

```cpp
class AvatarWidget {
public:
    void Create(lv_obj_t* parent, int x, int y, float scale = 1.0f);
    void SetMood(const char* emotion);       // neutral/happy/...
    void SetSpeaking(bool speaking);
    void SetListening(bool listening);
    void SetThinking(bool thinking);
    void SetEnabled(bool enabled);           // 停止动画/隐藏
    lv_obj_t* root() const;
private:
    lv_obj_t* root_ = nullptr;
    lv_obj_t* head_ = nullptr;
    lv_obj_t* left_eye_ = nullptr;
    lv_obj_t* right_eye_ = nullptr;
    lv_obj_t* mouth_ = nullptr;
    lv_obj_t* antenna_glow_ = nullptr;
    esp_timer_handle_t blink_timer_ = nullptr;
    esp_timer_handle_t mouth_timer_ = nullptr;
    // ...
};
```

实现要点：

- 全部用 `lv_obj_create` + 圆角/颜色/阴影，不用图片。
- `esp_timer` 做眨眼/嘴型；回调里必须拿 `DisplayLockGuard`（或由 RichUiDisplay 持锁调用 `AvatarWidget::Tick`）。
- 呼吸用 `lv_anim` 作用在 `head_` 的 `y` 上，不要用全屏重绘。
- `SetMood` 直接改眼睛宽高/位置、嘴形、腮红透明度；未知 emotion 回退 neutral。
- 两个实例：主人物（150×160）和环境模式迷你人物（缩放 0.48）。

### 4.4 `main/display/rich_ui/weather_icon.h/.cc`

`WeatherIconWidget`：

```cpp
class WeatherIconWidget {
public:
    void Create(lv_obj_t* parent, int size);
    void SetKind(UiWeatherKind kind, bool is_day);
private:
    lv_obj_t* root_ = nullptr;
    int size_ = 48;
    UiWeatherKind last_kind_ = UiWeatherKind::kUnknown;
};
```

- 只在 `kind` 变化时重建子对象；不要每次天气刷新都重建。
- 支持晴/多云/阴/雾/雨/雪/雷/未知；尺寸 20/48/64 自适应。
- 雨雪粒子不放在 icon 内，放在环境场景的背景层。

### 4.5 `main/display/rich_ui/rich_ui_display.h/.cc`

核心类：

```cpp
class RichUiDisplay : public SpiLcdDisplay {
public:
    RichUiDisplay(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel,
                  int width, int height, int offset_x, int offset_y,
                  bool mirror_x, bool mirror_y, bool swap_xy);
    ~RichUiDisplay() override;

    void SetupUI() override;
    void SetScene(UiScene scene) override;
    void SetTimeInfo(const UiTimeInfo& info) override;
    void SetWeatherInfo(const UiWeatherInfo& info) override;
    void SetActivationInfo(const UiActivationInfo& info) override;
    void SetUpgradeProgress(int percent, size_t bytes_per_sec) override;
    void SetNetworkInfo(const std::string& ssid, bool connected) override;
    void SetSpeakingActive(bool active) override;

    // 触摸初始化由板级完成探测/创建 handle，Display 负责注册 LVGL indev 与点击逻辑。
    void AttachTouch(esp_lcd_touch_handle_t touch);

    void SetStatus(const char* status) override;
    void ShowNotification(const char* notification, int duration_ms = 3000) override;
    void ShowNotification(const std::string& notification, int duration_ms = 3000) override;
    bool SetEmotion(const char* emotion) override;
    void SetChatMessage(const char* role, const char* content) override;
    void RemoveChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    void UpdateStatusBar(bool update_all = false) override;
    void SetPowerSaveMode(bool on) override;
    void SetTheme(Theme* theme) override;
    void SetPreviewImage(std::unique_ptr<LvglImage> image) override;
    void SetHideSubtitle(bool hide) override;

private:
    void BuildStatusBar();
    void BuildMainView();
    void BuildAmbientView();
    void BuildSystemView();
    void BuildToast();
    void ShowView(lv_obj_t* view, bool animate = true);
    void ApplyStandbyActive();
    void ApplyAmbient();
    void ApplyListening();
    void ApplyThinking();
    void ApplySpeaking();
    void ApplySystem(UiScene scene);
    void UpdateClockLabels();
    void UpdateWeatherLabels();
    void ApplyFonts();
    void StartAmbientParticles();
    void StopAmbientParticles();

    lv_obj_t* root_ = nullptr;
    lv_obj_t* main_view_ = nullptr;
    lv_obj_t* ambient_view_ = nullptr;
    lv_obj_t* system_view_ = nullptr;
    lv_obj_t* status_bar_ = nullptr;
    lv_obj_t* toast_ = nullptr;

    std::unique_ptr<AvatarWidget> avatar_;
    std::unique_ptr<AvatarWidget> mini_avatar_;
    std::unique_ptr<WeatherIconWidget> weather_icon_ambient_;
    std::unique_ptr<WeatherIconWidget> weather_icon_chip_;

    UiScene scene_ = UiScene::kBoot;
    UiTimeInfo time_;
    UiWeatherInfo weather_;
    std::string user_text_;
    std::string assistant_text_;
    std::string status_text_;
    // ...
};
```

**实现注意：**

- 所有 view/容器创建后先 `lv_obj_remove_style_all()`，再显式设置背景/边框/圆角，避免 LVGL 默认主题的 padding/border 破坏坐标。
- `~RichUiDisplay()` 必须先停止/删除 `esp_timer` 和 `lv_anim`，再让 LVGL 对象随屏幕销毁，避免回调访问已释放对象。
- 对话气泡 z-order 高于人物；允许遮住人物身体下半部（320×240 空间有限）。

**状态栏/电池必须自行实现。** 上游 `LvglDisplay::UpdateStatusBar()` 负责：
- 从 `Board::GetBatteryLevel(level, charging, discharging)` 取电池状态并选图标；
- 低电量（0%）时弹 `low_battery_popup_` 并播放 `OGG_LOW_BATTERY`；
- 每 10 秒更新网络图标。

富 UI 重写后这些逻辑不会自动发生。必须在新状态栏里重新实现（或至少：电池图标/充电态 + 低电量提示），否则会静默丢掉 FR-03.5/FR-12.x 的行为。

当前基础版 BOX-3 板级没有覆盖 `Board::GetBatteryLevel()`，默认返回 false，因此状态栏不得无条件画电池；只有接口返回有效数据时才显示。带电池底座需要另行接入监测。

### 4.6 `main/standby/weather_client.h/.cc`
```cpp
class WeatherClient {
public:
    bool Fetch(UiWeatherInfo& out);
private:
    static UiWeatherKind KindFromWmo(int code);
    static const char* ConditionFromWmo(int code);
};
```

- 只做 HTTP + 解析，不碰 UI。
- 返回 false 时保留旧数据由调用方决定。

### 4.7 `main/standby/standby_service.h/.cc`

```cpp
class StandbyService {
public:
    static StandbyService& GetInstance();
    void Initialize(Display* display);
    void OnDeviceStateChanged(DeviceState state);
    void OnNetworkConnected();
    void OnNetworkDisconnected();
    void RefreshWeatherNow();
    void Tick();  // 1s
private:
    void StartSntp();
    void StartWeatherTask();
    static void WeatherTaskEntry(void* arg);
    void WeatherLoop();
    Display* display_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    TaskHandle_t weather_task_ = nullptr;
    bool ambient_ = false;
    int64_t idle_since_us_ = 0;
    // ...
};
```

职责：

- 初始化 SNTP/时区。
- 每秒生成 `UiTimeInfo`（只在分钟变化时调用 `SetTimeInfo`）。
- 空闲超过阈值切 `kStandbyAmbient`；状态变化时重置。
- 天气任务：通知/定时唤醒，调用 `WeatherClient`，成功后 `display->SetWeatherInfo`。
- 网络事件：立即唤醒天气任务，失败后退避。

## 5. Display 接口扩展

在 `main/display/display.h` 中增加默认空实现，保证其他板卡/OLED 不受影响：

```cpp
#include "ui_types.h"

class Display {
    // ...
    virtual void SetScene(UiScene scene) { (void)scene; }
    virtual void SetTimeInfo(const UiTimeInfo& info) { (void)info; }
    virtual void SetWeatherInfo(const UiWeatherInfo& info) { (void)info; }
    virtual void SetActivationInfo(const UiActivationInfo& info) { (void)info; }
    virtual void SetUpgradeProgress(int percent, size_t bytes_per_sec) {
        (void)percent;
        (void)bytes_per_sec;
    }
    virtual void SetNetworkInfo(const std::string& ssid, bool connected) {
        (void)ssid;
        (void)connected;
    }
    virtual void SetSpeakingActive(bool active) { (void)active; }
};
```

> 命名统一用 `SetScene`/`SetTimeInfo`/`SetWeatherInfo`/`SetActivationInfo`/`SetUpgradeProgress`/`SetNetworkInfo`/`SetSpeakingActive`；不要用 `UpdateUI` 这种模糊接口。

## 6. Application 集成点

### 6.1 初始化

`Application::Initialize()`：

```cpp
auto display = board.GetDisplay();
display->SetupUI();
StandbyService::GetInstance().Initialize(display);
```

放在 `SetupUI` 之后、音频初始化之前/之后均可；建议在 `StartNetwork()` 之前。

### 6.2 状态切换

`Application::HandleStateChangedEvent()` 的 `switch` 内增加：

```cpp
switch (new_state) {
    case kDeviceStateStarting:
        display->SetScene(UiScene::kBoot);
        break;
    case kDeviceStateWifiConfiguring:
        display->SetScene(UiScene::kNetwork);
        break;
    case kDeviceStateActivating:
        display->SetScene(UiScene::kActivating);
        break;
    case kDeviceStateIdle:
        // 保留刚发生的错误提示：上游 idle 分支有同样的 last_error_message_ 守卫
        if (last_error_message_.empty()) {
            display->SetScene(UiScene::kStandbyActive);
        }
        break;
    case kDeviceStateConnecting:
        display->SetScene(UiScene::kConnecting);
        break;
    case kDeviceStateListening:
        display->SetScene(UiScene::kListening);
        break;
    case kDeviceStateSpeaking:
        display->SetScene(UiScene::kSpeaking);
        break;
    case kDeviceStateNotifying:
        display->SetScene(UiScene::kNotifying);
        break;
    case kDeviceStateUpgrading:
        display->SetScene(UiScene::kUpgrading);
        break;
    case kDeviceStateAudioTesting:
        display->SetScene(UiScene::kAudioTesting);
        break;
    default:
        break;
}

// 每个状态都通知一次，便于重置空闲计时/退出环境模式
StandbyService::GetInstance().OnDeviceStateChanged(new_state);
```

注意：

- 原有 `display->SetStatus/SetEmotion/SetChatMessage` 保留，富 UI 会消费/忽略；不要删除，以免其他 Display 回归。
- `kDeviceStateFatalError` **当前没有任何代码会进入**；错误走 `MAIN_EVENT_ERROR` → `Alert()` → `SetDeviceState(idle)`。因此：
  - 在 `MAIN_EVENT_ERROR` 分支调用 `display->SetScene(UiScene::kError)`；
  - 在 `Alert()` 里按 `status` 判断是否错误（低电量/激活提示不要误判）；
  - `DismissAlert()`（协议重连）会清 `last_error_message_`，这里也要把场景切回 `kStandbyActive`。
- `Notifying` 必须显式处理，否则 `StartNotification()` 从 Idle 进入后仍停留在待机场景。
- `AudioTesting` 复用 Listening 布局。
- `Alert()` 同时用于激活、升级、资源下载、服务端告警和错误，不能根据状态字符串猜测场景。激活、升级和 `MAIN_EVENT_ERROR` 都必须在各自明确的调用点更新场景。

### 6.3 STT → Thinking

在 `protocol_->OnIncomingJson` 的 `stt` 分支，`SetChatMessage("user", ...)` 之后：

```cpp
if (GetDeviceState() == kDeviceStateListening) {
    display->SetScene(UiScene::kThinking);
}
```

必须在主任务/Schedule 内执行，不要在协议回调线程直接切 UI。现有代码已经用 `Schedule`，在 lambdas 内加即可。

### 6.4 激活

`Application::ShowActivationCode(code, message)`：

```cpp
auto display = Board::GetInstance().GetDisplay();
UiActivationInfo info;
info.code = code;
info.message = message;
display->SetActivationInfo(info);
```

`SetActivationInfo` 负责显示验证码页；`Alert` 仍保留音频/表情逻辑。

仅有 `activation.challenge`（无 code）时，`ShowActivationCode` 不会被调用；需要在激活循环里补：

```cpp
if (ota_->HasActivationCode()) {
    ShowActivationCode(ota_->GetActivationCode(), ota_->GetActivationMessage());
} else if (ota_->HasActivationChallenge()) {
    UiActivationInfo info;
    info.message = ota_->GetActivationMessage();
    display->SetActivationInfo(info);
}
```

### 6.5 网络事件

`HandleNetworkConnectedEvent()` / `HandleNetworkDisconnectedEvent()`：

```cpp
StandbyService::GetInstance().OnNetworkConnected();
StandbyService::GetInstance().OnNetworkDisconnected();
```

在 `Application::Initialize` 的 `NetworkEvent` 回调里，把 SSID（`data`）传给 UI：

```cpp
display->SetNetworkInfo(data, true);   // Connected
display->SetNetworkInfo("", false);    // Disconnected
```

用于连接页显示 SSID、状态栏在线/离线。不要再次调用 `board.SetNetworkEventCallback()`——那会覆盖 Application 已经注册的回调。

### 6.6 升级进度

`Application::UpgradeFirmware()` 的 `Ota::Upgrade` 回调目前只通过 `SetChatMessage("system", "62% 128KB/s")` 传字符串。为了画进度条，需要：

```cpp
bool upgrade_success = Ota::Upgrade(url, [this, display](int progress, size_t speed) {
    Schedule([display, progress, speed]() {
        display->SetUpgradeProgress(progress, speed);
    });
});
```

保留 `SetChatMessage` 用于版本/提示文本，但进度条/百分比读 `SetUpgradeProgress`。

默认 `CONFIG_RICH_UI_MANUAL_UPSTREAM_SYNC=y`。`CheckNewVersion()` 仍执行完整 OTA 查询并应用服务器时间、MQTT/WebSocket、激活信息，但检测到官方新固件时只记录日志并跳过自动下载：

```cpp
if (ota_->HasNewVersion()) {
#if CONFIG_RICH_UI_MANUAL_UPSTREAM_SYNC
    ESP_LOGW(TAG, "Official firmware %s ignored; merge upstream manually",
             ota_->GetFirmwareVersion().c_str());
#else
    if (UpgradeFirmware(ota_->GetFirmwareUrl(), ota_->GetFirmwareVersion())) {
        return;
    }
#endif
}
```

该配置不改变 OTA 请求、响应或签名协议，只决定是否安装响应中的固件。官方配置、服务器时间、激活和语音服务继续正常工作。

### 6.7 字幕语义

`tts.sentence_start` 每次发送的是**完整句子**，`SetChatMessage("assistant", text)` 每次**替换**上一句。若 UI 要显示“最近 3 行”，`RichUiDisplay` 必须自己维护一个句子环形缓冲并拼接；协议没有逐 token 的部分文本。

### 6.8 立即停止回答动效

`AbortSpeaking()` 发出协议中止后，真实 `DeviceState` 可能仍短暂停留在 Speaking，直到服务端 `tts.stop`。为了满足“打断时动画立即停止”，在 `Application::AbortSpeaking()` 内同时调用：

```cpp
Board::GetInstance().GetDisplay()->SetSpeakingActive(false);
```

`RichUiDisplay` 收到后立即停止嘴型、声波和相关定时器；后续 `SetScene` 仍以状态机为准。

### 6.9 屏幕关闭/电源

BOX-3 当前没有 sleep timer；不要新增自动休眠。保持 `SetPowerSaveLevel(LOW_POWER)` 的 Wi-Fi 省电即可。若未来接电池底座，再单独加策略。

## 7. 时间服务

### 7.1 SNTP

```cpp
#include <esp_sntp.h>
#include <time.h>

setenv("TZ", CONFIG_RICH_UI_TIMEZONE, 1);  // "CST-8"
tzset();

esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
esp_sntp_setservername(0, "ntp.aliyun.com");
esp_sntp_setservername(1, "cn.pool.ntp.org");
esp_sntp_setservername(2, "pool.ntp.org");
esp_sntp_init();
```

- `esp_sntp_*` 是当前推荐 API；`sntp_*` 是遗留别名。头文件见 `components/lwip/include/apps/esp_sntp.h`。
- 在网络连接后也可以再次调用 `esp_sntp_restart()`，加快首次同步。
- 系统时间必须只有一种语义：UTC。`CONFIG_RICH_UI_USE_UTC_SYSTEM_TIME=y` 时，`Ota::CheckVersion()` 把 `server_time.timestamp` 按 UTC 写入，不能再把 `timezone_offset` 加进 `time_t`；`timezone_offset` 只作为显示元数据。
- SNTP 与 OTA 都写入 UTC，`localtime_r()` 统一应用一次 `CONFIG_RICH_UI_TIMEZONE`。这修复了上游默认行为“先把 offset 加进系统时间”与 POSIX TZ 同时使用时双重偏移的问题。
- 关闭富 UI 时保留上游原有的 OTA 时间行为，避免影响其他板卡。

### 7.2 时间有效性

```cpp
time_t now = time(nullptr);
struct tm tm;
localtime_r(&now, &tm);
bool valid = (tm.tm_year + 1900) >= 2025;
```

- 未同步时 UI 显示 `--:--`，不要显示 1970。
- `UiTimeInfo.weekday` 用 `tm_wday`；中文星期数组 `{"日","一","二","三","四","五","六"}`。
- 修改 OTA 时间处理后，默认 UI、富 UI 和 SNTP 三条路径都要测试北京/广州时间是否只偏移一次。

## 8. 天气服务

### 8.1 接口

```
https://api.open-meteo.com/v1/forecast
  ?latitude={lat}
  &longitude={lon}
  &current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,weather_code,wind_speed_10m
  &daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max
  &timezone=auto
  &forecast_days=1
```

- Open-Meteo 免 API Key；免费/商用条款以官网为准，README 中标注 attribution。
- 只发送经纬度，不发设备 ID/音频。

### 8.2 HTTP

```cpp
auto network = Board::GetInstance().GetNetwork();
auto http = network->CreateHttp(0);
http->SetTimeout(10000);
http->SetHeader("User-Agent", "xiaozhi-esp32-box3-rich-ui/1.0");
auto opened = http->Open("GET", url);
auto status = http->GetStatusCode();
auto body = http->ReadAll();  // 响应上限由 WeatherClient 再校验
http->Close();
```

- 复用 `NetworkInterface::CreateHttp()`，与 OTA、assets 和通知下载使用同一网络抽象及证书配置；不要在富 UI 文件中直接引入 `esp_http_client`。
- 仍需保留证书 bundle；当前仓库设置了 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y`。
- 时间未同步时 HTTPS 可能证书校验失败；先检查时间有效性，或先完成 OTA/SNTP。
- 失败退避：60 s 后重试；成功 30 min 后刷新；网络恢复立即重试。

### 8.3 JSON 解析

```cpp
CJsonUniquePtr root(cJSON_ParseWithLength(body.data(), body.size()));
auto current = cJSON_GetObjectItem(root.get(), "current");
auto daily = cJSON_GetObjectItem(root.get(), "daily");
auto temp_json = cJSON_GetObjectItem(current, "temperature_2m");
auto code_json = cJSON_GetObjectItem(current, "weather_code");
float temp = cJSON_IsNumber(temp_json) ? temp_json->valuedouble : 0;
int code = cJSON_IsNumber(code_json) ? code_json->valueint : -1;
// daily 是数组，先判空/数组类型，再取 [0]
```

- 所有 `cJSON_GetObjectItem` 都要判空/类型，避免脏数据崩溃。
- `daily.weather_code` 是数组，取第 0 个。
- `timezone=auto` 返回本地时间字段，但我们只用数值，不解析字符串时间。

### 8.4 WMO 映射

| code | 天气 | kind |
| --- | --- | --- |
| 0 | 晴 | Sunny |
| 1 | 大部晴朗 | PartlyCloudy |
| 2 | 多云 | PartlyCloudy |
| 3 | 阴 | Cloudy |
| 45,48 | 雾 | Fog |
| 51,53,55,56,57 | 毛毛雨/冻雨 | Drizzle |
| 61,63,65,66,67 | 小雨/中雨/大雨/冻雨 | Rain |
| 71,73,75,77 | 小雪/中雪/大雪/雪粒 | Snow |
| 80,81,82 | 阵雨 | Rain |
| 85,86 | 阵雪 | Snow |
| 95,96,99 | 雷阵雨/雷暴冰雹 | Thunder |
| 其他 | 未知 | Unknown |

## 9. 触摸集成

### 9.1 硬件

- I2C：SDA=GPIO8，SCL=GPIO18（与 ES8311/ES7210 共用总线）。
- INT：GPIO3。
- RST：与 LCD 共用 GPIO48（`esp_lcd_touch_config_t.rst_gpio_num = GPIO_NUM_NC`，由 LCD reset 一起复位）。
- 控制器：按官方 BSP 顺序先探测 GT911（0x5D/0x14），均失败后探测 TT21100（0x24）。
- 依据：[ESP-BOX-3 官方硬件概览](https://github.com/espressif/esp-box/blob/master/docs/hardware_overview/esp32_s3_box_3/hardware_overview_for_box_3_cn.md)、[ESP-BSP BOX-3 触摸探测源码](https://github.com/espressif/esp-bsp/blob/master/bsp/esp-box-3/esp-box-3.c)。

### 9.2 初始化流程

1. 复用板级 `i2c_bus_`（已在 `InitializeI2c()` 创建）。
2. `i2c_master_probe` 0x5D、0x14、0x24。
3. `esp_lcd_new_panel_io_i2c` + `esp_lcd_touch_new_i2c_gt911` / `_tt21100`。
4. `esp_lcd_touch_config_t`：`x_max=320`、`y_max=240`、`rst_gpio_num=GPIO_NUM_NC`、`int_gpio_num=GPIO_NUM_3`、`levels.reset=0`、`levels.interrupt=0`；TT21100 时 `flags.mirror_x=1`。
5. 另建 `lvgl_port_touch_cfg_t touch_cfg = {.disp = lv_display_get_default(), .handle = tp};`，调用 `lvgl_port_add_touch(&touch_cfg)` 并检查返回的 `lv_indev_t*` 非空。
6. 如果探测/初始化失败，`ESP_LOGW` 后继续，不影响 BOOT/语音。

### 9.3 依赖

`main/idf_component.yml` 已有 `espressif/esp_lcd_touch_gt911: ^1.2.1`；TT21100 新增：

```yaml
espressif/esp_lcd_touch_tt21100:
  version: "^1"
  rules:
    - if: target in [esp32s3]
```

GT911 和 TT21100 都探测失败时只记录警告并降级，不影响 BOOT/语音。

### 9.4 事件绑定

- 在 `RichUiDisplay::SetupUI()` 里创建全屏 `touch_root_`（透明、可点击），或给 `root_` 加 `LV_OBJ_FLAG_CLICKABLE`。
- 点击回调：

```cpp
static void OnScreenClicked(lv_event_t* e) {
    auto self = static_cast<RichUiDisplay*>(lv_event_get_user_data(e));
    if (!self) return;
    // 命中天气卡时只刷新并重置环境计时；其他区域才退出/切换对话
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (self->HitWeatherCard(p)) {
        StandbyService::GetInstance().RefreshWeatherNow();
        StandbyService::GetInstance().ResetAmbientTimer();
        return;
    }
    Application::GetInstance().ToggleChatState();
}
```

- `ToggleChatState()` 已覆盖 idle→开始、listening→停止、speaking→打断，优先复用。
- 触摸回调运行在 LVGL 任务，`Application::ToggleChatState` 只是设置事件位，线程安全。
- 天气刷新要防抖（30 s 冷却）。
- 环境模式内的天气卡点击属于非唤醒交互：刷新并重置空闲计时，但保持 Ambient 场景。

## 10. 字体与资源

### 10.1 字体

| 用途 | 字体 | 说明 |
| --- | --- | --- |
| 静态中文 | `rich_ui_font_16` | 仓库内生成的 16 px 子集，覆盖全部静态 UI 文案 |
| 数字 | `lv_font_montserrat_12/16/28/48` | 时间/温度 |
| 聊天/服务端文本 | `current_theme_->text_font()` | assets 后为 Noto CJK common；支持动态字形 |
| 图标 | `current_theme_->icon_font()` | Wi-Fi/电池等 Material Symbols |

`rich_ui_font_16` 由 `scripts/fonts/generate_rich_ui_font.*` 从集中维护的静态文案字符集生成，生成结果提交到 `main/display/rich_ui/fonts/rich_ui_font_16.c`。生成脚本必须可重复执行，记录 `lv_font_conv` 版本和源字体许可证。

不要全局修改 `sdkconfig.defaults` 打开 CJK 和 Montserrat 字号，以免所有板卡一起增大固件。通过 BOX-3 富 UI 的 Kconfig `select` 或该板卡 variant 的 `sdkconfig_append` 启用：

```ini
CONFIG_LV_FONT_MONTSERRAT_12=y
CONFIG_LV_FONT_MONTSERRAT_16=y
CONFIG_LV_FONT_MONTSERRAT_28=y
CONFIG_LV_FONT_MONTSERRAT_48=y
```

> LVGL 9.5 的内置 `lv_font_source_han_sans_sc_16_cjk` 不覆盖本 UI 的“嗨、按、雾、连”等字符，因此不作为静态文案字体。聊天仍用主题字体 + 动态字形。

### 10.2 资源策略

- 首版不使用 PNG/GIF；人物/天气图标全部 LVGL 图元。
- 不依赖 assets 分区也能显示静态 UI；聊天长文本依赖主题字体/动态字形。
- 保留 `FLASH_DEFAULT_ASSETS` 默认值；文档说明可以替换自定义 assets，但富 UI 不强制。

### 10.3 主题切换

`LvglDisplay::SetTextFont()` 在 assets 加载后调用 `SetTheme(current_theme_)`。富 UI 的 `SetTheme`：

```cpp
void RichUiDisplay::SetTheme(Theme* theme) {
    Display::SetTheme(theme);  // 只保存设置，不碰上游控件
    DisplayLockGuard lock(this);
    auto* lvgl_theme = static_cast<LvglTheme*>(theme);
    // 把聊天字幕、Toast、状态文字改成 lvgl_theme->text_font()->font()
    // 把 Wi-Fi/电池图标改成 icon_font
    // 背景色保持富 UI 固定深色，不跟随 light/dark，避免破坏视觉
}
```

## 11. Kconfig

在 `main/Kconfig.projbuild` 的显示风格附近增加：

```kconfig
menuconfig ESP_BOX3_RICH_UI
    bool "ESP32-S3-BOX-3 rich UI (LVGL scenes)"
    default y
    depends on BOARD_TYPE_ESP32_S3_BOX_3 && USE_DEFAULT_MESSAGE_STYLE
    help
        Enable the rich scene-based UI for ESP32-S3-BOX-3.
        Disable to use the upstream default message UI.

if ESP_BOX3_RICH_UI
    config RICH_UI_WEATHER_ENABLE
        bool "Enable weather"
        default y

    config RICH_UI_WEATHER_LATITUDE
        string "Weather latitude"
        default "23.1291"
        depends on RICH_UI_WEATHER_ENABLE

    config RICH_UI_WEATHER_LONGITUDE
        string "Weather longitude"
        default "113.2644"
        depends on RICH_UI_WEATHER_ENABLE

    config RICH_UI_WEATHER_CITY
        string "Weather city label"
        default "广州"
        depends on RICH_UI_WEATHER_ENABLE

    config RICH_UI_TIMEZONE
        string "POSIX timezone"
        default "CST-8"

    config RICH_UI_AMBIENT_TIMEOUT_SEC
        int "Idle seconds before ambient clock"
        default 60
        range 10 3600

    config RICH_UI_WEATHER_REFRESH_MIN
        int "Weather refresh interval (minutes)"
        default 30
        range 5 240
        depends on RICH_UI_WEATHER_ENABLE

    config RICH_UI_TOUCH_ENABLE
        bool "Enable BOX-3 touch (GT911, then TT21100 fallback)"
        default y

    config RICH_UI_MANUAL_UPSTREAM_SYNC
        bool "Keep official config/activation but skip firmware auto-update"
        default y
        help
            Continue using the official OTA endpoint for configuration,
            activation, server time and transports. Ignore firmware images
            offered by that endpoint so the custom rich UI is merged manually.

    config RICH_UI_USE_UTC_SYSTEM_TIME
        bool "Store OTA and SNTP time as UTC"
        default y
        help
            Do not add server_time.timezone_offset to time_t. Apply the
            configured POSIX timezone once when formatting local time.

    config RICH_UI_NIGHT_DIM
        bool "Dim backlight at night"
        default n

    config RICH_UI_RAIN_SNOW_FX
        bool "Rain/snow particles in ambient mode"
        default y
endif
```

> `RICH_UI_TIMEZONE` 使用 POSIX TZ 字符串（`CST-8`），不是 IANA 名称；Open-Meteo 的 `timezone=auto` 与显示时区无关。

## 12. CMake / 板级集成

### 12.1 `main/CMakeLists.txt`

在源文件列表后追加：

```cmake
if(CONFIG_ESP_BOX3_RICH_UI)
    list(APPEND SOURCES
        "display/rich_ui/rich_ui_display.cc"
        "display/rich_ui/avatar.cc"
        "display/rich_ui/weather_icon.cc"
        "display/rich_ui/fonts/rich_ui_font_16.c"
        "standby/standby_service.cc"
        "standby/weather_client.cc"
    )
    list(APPEND INCLUDE_DIRS
        "display/rich_ui"
        "standby"
    )
endif()
```

### 12.2 板级显示

`esp_box3_board.cc`：

```cpp
#if CONFIG_USE_EMOTE_MESSAGE_STYLE
    display_ = new emote::EmoteDisplay(...);
#elif CONFIG_ESP_BOX3_RICH_UI
    display_ = new richui::RichUiDisplay(panel_io, panel,
        DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y,
        DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
#else
    display_ = new SpiLcdDisplay(...);
#endif
```

### 12.3 触摸初始化

在 `EspBox3Board` 增加：

```cpp
#if CONFIG_RICH_UI_TOUCH_ENABLE
    void InitializeTouch();
    esp_lcd_touch_handle_t touch_ = nullptr;
#endif
```

- `InitializeTouch()` 在 `InitializeIli9341Display()` 之后调用（LVGL 已经初始化）。
- `lvgl_port_add_touch` 需要 `lv_display_t*`；`LcdDisplay` 的 `display_` 成员在 `LvglDisplay` 中是 protected，`RichUiDisplay` 可以直接访问。
- 推荐：板级只负责探测/创建 `esp_lcd_touch_handle_t`，然后调用 `RichUiDisplay::AttachTouch(touch)`；Display 内部完成 `lvgl_port_add_touch` 和点击命中测试。这样 LVGL 端口/显示对象都在 Display 内部。

### 12.4 `config.h`

增加：

```cpp
#define DISPLAY_TOUCH_INT_GPIO GPIO_NUM_3
// RST 与 LCD 共用 GPIO48，触摸配置里用 GPIO_NUM_NC
```

## 13. 构建、烧录与免费服务

### 13.1 环境

```bash
# 安装 ESP-IDF release/v6.1
git clone -b release/v6.1 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32s3 && . ./export.sh
```

Windows 用 `install.ps1 esp32s3` + `export.ps1`。
本机已有 `C:\esp\esp-idf` 的 `release/v6.1` 源码，但 IDF Python venv 和 host 编译器尚未就绪；M1 之前必须先修复并记录 `idf.py --version`。

### 13.2 编译

```bash
cd esp32-s3-box-3-xiaozhi
idf.py set-target esp32s3
idf.py menuconfig
# Xiaozhi Assistant -> Target Board -> Espressif ESP32-S3-BOX-3
# Xiaozhi Assistant -> Select display style -> Enable default message style
# Xiaozhi Assistant -> ESP32-S3-BOX-3 rich UI -> 配置城市/超时
idf.py build
```

或走仓库脚本：

```bash
python3 scripts/build.py espressif/esp32-s3-box-3 --name esp-box-3 \
  --language zh-CN --wake-word nihaoxiaozhi
```

### 13.3 烧录

```bash
idf.py -p COMx flash monitor
```

- 首次烧录需要包含 assets 分区（默认构建会生成/烧录）。
- 如果只烧 app，可能没有聊天字体/表情资源；富 UI 静态中文仍由仓库内置子集字体保证。

### 13.4 免费服务激活

1. 设备联网后进入激活页，显示 6 位验证码。
2. 浏览器打开 `https://xiaozhi.me`，注册/登录。
3. 控制台添加设备，输入验证码绑定。
4. 绑定成功后设备自动进入待机；默认使用官方免费 Qwen 实时模型。
5. 不改 OTA 地址、不需要 API Key、不需要自建服务器。
6. 官方 OTA 仍返回配置和激活信息，但响应中的固件版本默认跳过；上游代码由人工合并。

> 免费额度/模型以 `xiaozhi.me` 当前政策为准；如果官方调整，设备端无需改代码，只需在控制台配置。

## 14. 线程与锁

| 上下文 | 允许操作 |
| --- | --- |
| Application 主任务 | 调用 `SetScene`/`SetChatMessage`/`SetStatus`；内部持锁 |
| LVGL 任务 | 触摸回调；只发事件/短操作，不阻塞 |
| StandbyService 定时器 | 生成时间结构；调用 `SetTimeInfo`/`SetScene`；短操作 |
| Weather 任务 | HTTP/JSON；调用 `SetWeatherInfo`；不得直接操作 LVGL |
| 音频任务 | 不碰 UI |

规则：

1. 所有 LVGL 写操作必须在 `DisplayLockGuard` 内；`RichUiDisplay` 的 public 方法内部加锁。
2. 定时器回调不要做 HTTP/文件 IO。
3. 天气任务栈 ≥ 8 KB；通过 `NetworkInterface::CreateHttp()` 创建的资源必须调用 `Close()`。
4. `SetScene` 不要在 LVGL 回调里递归调用；触摸回调用 `Application::Schedule` 或事件位。
5. 场景切换时先停止旧动画（`lv_anim_delete` / timer stop），再隐藏旧 view。

## 15. 测试计划

### 15.1 构建测试

- `idf.py build` 通过（ESP32-S3，ESP-IDF 6.1）。
- 关闭 `CONFIG_ESP_BOX3_RICH_UI` 再 build，确认上游默认 UI 不受影响。
- 关闭 `CONFIG_RICH_UI_WEATHER_ENABLE` 再 build，确认无未使用变量/链接错误。
- 关闭 `CONFIG_RICH_UI_TOUCH_ENABLE` 再 build。
- 选择 WeChat/Emote 显示风格时，`CONFIG_ESP_BOX3_RICH_UI` 应不可选（`depends on USE_DEFAULT_MESSAGE_STYLE`）。

### 15.2 Host 单测（可选但推荐）

- WMO code → 天气词/kind 映射。
- Open-Meteo JSON 解析（正常/缺字段/脏数据）。
- 时间格式化（跨天、星期、无效时间）。
- 静态字体字符覆盖检查：所有富 UI 静态文案字符必须存在于 `rich_ui_font_16`。
- OTA UTC 时间与 `CST-8` 本地显示只偏移一次。

### 15.3 硬件冒烟

| 项 | 操作 | 期望 |
| --- | --- | --- |
| 启动 | 上电 | 3 s 内出现 Boot，随后联网/激活 |
| 激活 | 首次绑定 | 显示验证码，绑定后进待机 |
| 官方 OTA | 模拟更高官方固件版本 | 配置/激活继续，默认日志提示跳过固件，不覆盖富 UI |
| 待机 | 静置 60 s | 切环境模式，时间/天气正确 |
| 唤醒 | 说“你好小智” | ≤ 500 ms 进入聆听 |
| 对话 | 问天气 | 聆听→思考→回答，字幕正确 |
| 打断 | 回答中按 BOOT/点屏 | 立即停止，回聆听/待机 |
| 断网 | 拔路由器 | 显示离线；恢复行为按 `78/esp-wifi-connect` 实测，若不能自动重连则补显式重试 |
| 通知 | 服务端下发 notify | 进入 Notifying 场景，字幕/音频正常，结束后回待机 |
| 音频测试 | 配网模式长按/按键 | AudioTesting 复用 Listening 布局，不崩溃 |
| 错误 | 模拟服务端连接失败 | Error 场景出现；恢复后回待机（验证 `last_error_message_` 守卫） |
| 天气失败 | 断网/改错经纬度 | 显示占位，不崩溃 |
| 触摸 | 点人物/环境模式天气卡 | 开始对话；天气卡刷新且不退出环境模式 |
| 长稳 | 24 h | 无看门狗、无泄漏、无花屏 |

## 16. 风险与取舍

| 风险 | 处理 |
| --- | --- |
| `LcdDisplay::SetTheme` 空指针 | 富 UI 重写 `SetTheme`，绝不调用基类实现 |
| 中文字体缺失 | 仓库内生成并校验 16 px 子集字体；聊天用主题字体；assets 默认烧录 |
| 触摸批次差异 | GT911 优先，TT21100 自动回退；都失败时降级 |
| LVGL 对象过多 | 场景复用、图标缓存、只创建一次 |
| 动画掉帧 | 只动画小对象；限制粒子；静态场景停动画 |
| 天气 HTTPS 失败 | 先校时；证书 bundle；失败退避/旧数据 |
| 免费服务变化 | 不改协议；文档说明；可切自建服务器 |
| 上游 rebase | 新文件为主，Application 只加钩子；`UPSTREAM.md` 记录版本，官方固件默认不自动覆盖 |

## 17. 文件变更清单（预计）

新增：

- `main/display/ui_types.h`
- `main/display/rich_ui/ui_theme.h`
- `main/display/rich_ui/avatar.h/.cc`
- `main/display/rich_ui/weather_icon.h/.cc`
- `main/display/rich_ui/fonts/rich_ui_font_16.c`
- `main/display/rich_ui/rich_ui_display.h/.cc`
- `main/standby/weather_client.h/.cc`
- `main/standby/standby_service.h/.cc`
- `scripts/fonts/generate_rich_ui_font.*`
- `docs/rich-ui/*`
- `UPSTREAM.md`

修改：

- `main/display/display.h`
- `main/application.cc/.h`
- `main/boards/espressif/esp32-s3-box-3/esp_box3_board.cc`
- `main/boards/espressif/esp32-s3-box-3/config.h`
- `main/boards/espressif/esp32-s3-box-3/config.json`
- `main/Kconfig.projbuild`
- `main/CMakeLists.txt`
- `main/ota.cc`
- `main/idf_component.yml`（TT21100 自动回退）
- `main/boards/espressif/esp32-s3-box-3/README.md`（构建/激活说明）

## 18. 编码规范

- 遵循仓库 `.clang-format`（Google C++ 风格）。
- 只用 `std::unique_ptr`/裸指针按现有风格；不要引入异常/大依赖。
- UI 字符串用 UTF-8；中文静态文本只在 `rich_ui` 内。
- 日志用 `ESP_LOGI/W/E`，TAG 统一 `RichUI`/`Standby`/`Weather`。
- 不修改 `main/assets/lang_config.h`（生成文件）。
- 不提交 `sdkconfig`、`build/`、`managed_components/`。
