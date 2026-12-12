#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace richui {

// Quick control panel, the "swipe down from the top" overlay.
//
// Design (following the Android/iOS model described in docs/rich-ui/10-os-shell.md):
//   * It lives in the LVGL top layer, not inside a scene view, so the scene
//     underneath keeps running and is never destroyed or rebuilt.
//   * The panel follows the finger: the drag offset maps directly to the panel's
//     y position, and on release it snaps open or closed by distance *and*
//     velocity, so a short flick still opens it.
//   * The scrim behind the panel dims the scene without making it unreadable.
//
// The panel never mutates device state itself. Brightness, volume and mute are
// applied through the callbacks provided by the display, which keeps hardware
// access in the layer that already owns it.
class QuickPanel {
public:
    // Reports a new value while the user drags a slider, so the change is
    // audible/visible immediately rather than only on release.
    using IntCallback = std::function<void(int)>;
    using ToggleCallback = std::function<void(bool)>;
    using ActionCallback = std::function<void()>;

    QuickPanel() = default;
    ~QuickPanel();

    void Create(lv_obj_t* parent, int width, int height);
    void Destroy();

    // Attaches the drag handler to the status bar so a swipe anywhere on it
    // opens the panel.
    void AttachGestureTarget(lv_obj_t* target);
    // Lets a vertical drag that starts on a slider move the panel instead of
    // being swallowed by the slider.
    void AttachSliderDragForwarding(lv_obj_t* slider);

    void Open();
    void Close();
    void Toggle();
    // Re-raises the panel above sibling views after another object was moved to
    // the foreground (scene switches do this on every transition).
    void RaiseAbove();
    bool IsOpen() const { return open_; }
    // True while the user is dragging, used to suppress tap-to-chat.
    bool IsDragging() const { return dragging_; }
    // True for a short window after a drag ends. The status bar's click handler
    // checks this so the tap that terminates a swipe does not also start a
    // conversation -- that bug made a swipe open the panel and immediately
    // trigger a chat at the same time.
    bool ConsumeSwipeTapGuard();
    // True for ~400 ms after the panel opened. A swipe that opens the panel also
    // emits a release which can start a conversation; without this window the
    // resulting scene change closed the panel the instant it appeared.
    bool JustOpened() const;
    // Current y of the panel and its travel range, reported by /state so layout
    // bugs can be measured instead of guessed from a screenshot.
    int CurrentY() const;
    int PanelHeight() const { return panel_height_; }

    // Push current hardware state into the controls.
    void SetBrightness(int percent);
    void SetVolume(int percent);
    void SetMuted(bool muted);
    void SetWifiState(bool connected, const std::string& ssid);
    void SetBatteryState(bool valid, int level, bool charging);
    // 表头电池槽当前是否真的可见。由 /state 报告，这样「面板有电池图标、
    // 状态栏没有」可以直接断言，而不必靠截图争论。
    bool BatterySlotVisible() const;
    void SetClockText(const char* text);

    void SetBrightnessCallback(IntCallback callback) { on_brightness_ = std::move(callback); }
    void SetVolumeCallback(IntCallback callback) { on_volume_ = std::move(callback); }
    void SetMuteCallback(ToggleCallback callback) { on_mute_ = std::move(callback); }
    void SetRefreshCallback(ActionCallback callback) { on_refresh_ = std::move(callback); }
    void SetNightModeCallback(ToggleCallback callback) { on_night_ = std::move(callback); }
    void SetRadarChatCallback(ToggleCallback callback) { on_radar_chat_ = std::move(callback); }

    // 「雷达聊天」开关：控制雷达触发的主动问候是否出声。
    // 面板本身不知道雷达与持久化，只上报意图；是否显示这个开关也由外部决定
    // （没有雷达功能的构建里不该出现一个点了没用的按钮）。
    // 必须在 Create() 之前调用，因为开关是 Create 时一并建出来的。
    void SetRadarChatSupported(bool supported) { radar_chat_supported_ = supported; }
    // 把当前开关状态推进界面（来自 NVS 的初始值，或别处改动后的同步）。
    void SetRadarChat(bool on);
    bool RadarChatSupported() const { return radar_chat_supported_; }

private:
    void BuildScrim(lv_obj_t* parent);
    void BuildPanel(lv_obj_t* parent);
    void BuildHeader(lv_obj_t* parent);
    void BuildQuickToggles(lv_obj_t* parent);
    void BuildSliders(lv_obj_t* parent);
    void BuildFooter(lv_obj_t* parent);
    void AnimateTo(int target_y, bool opened);
    void UpdateBatteryLabel();
    lv_obj_t* CreateToggle(lv_obj_t* parent, int x, int y, const char* icon, const char* caption,
                           bool active, lv_obj_t** icon_out, lv_obj_t** caption_out,
                           lv_obj_t** pill_out);

    static void PanelGestureEvent(lv_event_t* event);
    static void SliderDragEvent(lv_event_t* event);
    static void SliderEvent(lv_event_t* event);
    static void ToggleEvent(lv_event_t* event);
    static void RefreshEvent(lv_event_t* event);
    static void CloseEvent(lv_event_t* event);
    static void ScrimEvent(lv_event_t* event);

    lv_obj_t* scrim_ = nullptr;
    lv_obj_t* panel_ = nullptr;
    // The object that can reveal the panel (the status bar). Stored so the shared
    // gesture handler can tell "swipe to reveal" from "swipe to hide".
    lv_obj_t* gesture_target_ = nullptr;
    lv_obj_t* handle_ = nullptr;
    lv_obj_t* clock_label_ = nullptr;
    lv_obj_t* battery_label_ = nullptr;
    lv_obj_t* wifi_label_ = nullptr;

    // 快捷开关一行最多 5 个：静音、夜灯、雷达聊天（可选）、刷新、收起。
    // 位置由 toggle_kinds_ 决定，不再靠固定下标，这样「雷达聊天」不存在时
    // 其余按钮自动顺位，事件处理也不会点到错的功能。
    static constexpr int kMaxToggles = 5;
    enum class ToggleKind : uint8_t { kMute, kNight, kRadarChat, kRefresh, kClose };
    std::array<lv_obj_t*, kMaxToggles> toggle_pills_{};
    std::array<lv_obj_t*, kMaxToggles> toggle_icons_{};
    std::array<lv_obj_t*, kMaxToggles> toggle_captions_{};
    std::array<ToggleKind, kMaxToggles> toggle_kinds_{};
    int toggle_count_ = 0;
    // 返回某类开关所在的位置，不存在返回 -1。
    int SlotOf(ToggleKind kind) const;
    // 统一的开关高亮样式：边框、底色、图标色、文字色一起切。
    void ApplyToggleStyle(int slot, bool active);

    lv_obj_t* brightness_slider_ = nullptr;
    lv_obj_t* brightness_label_ = nullptr;
    lv_obj_t* volume_slider_ = nullptr;
    lv_obj_t* volume_label_ = nullptr;

    IntCallback on_brightness_;
    IntCallback on_volume_;
    ToggleCallback on_mute_;
    ToggleCallback on_night_;
    ToggleCallback on_radar_chat_;
    ActionCallback on_refresh_;

    int width_ = 320;
    int height_ = 240;
    int panel_height_ = 168;
    int panel_y_ = 0;      // Current y of the panel (0 = fully open).
    bool open_ = false;
    bool dragging_ = false;
    bool muted_ = false;
    bool night_mode_ = false;
    bool radar_chat_supported_ = false;
    bool radar_chat_ = true;  // 与 NVS 默认值一致；真实值由 SetRadarChat 推入
    int drag_start_y_ = 0;
    int drag_start_panel_y_ = 0;
    int last_drag_y_ = 0;
    int32_t drag_velocity_ = 0;
    int64_t last_drag_us_ = 0;
    int pending_brightness_ = -1;
    int pending_volume_ = -1;
    int64_t swipe_tap_guard_until_us_ = 0;
    int64_t opened_at_us_ = 0;
    bool battery_valid_ = false;
    int battery_level_ = 0;
    bool battery_charging_ = false;
    std::string ssid_;
    bool wifi_connected_ = false;
};

}  // namespace richui
