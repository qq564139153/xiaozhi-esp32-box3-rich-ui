#pragma once

#include "avatar.h"
#include "lcd_display.h"
#include "quick_panel.h"
#include "ui_types.h"
#include "weather_icon.h"

#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_touch.h>
#include <esp_lvgl_port.h>
#include <lvgl.h>

#include <array>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace richui {

// Scene-based rich UI for the ESP32-S3-BOX-3.
//
// Structure:
//   root_
//     status_bar_      always visible: clock, Wi-Fi, volume, battery, drag handle
//     main_view_       standby / listening / thinking / speaking
//     ambient_view_    clock + weather card, shown after an idle timeout
//     system_view_     boot / network / activation / upgrade / error
//     toast_, notification_label_, low_battery_popup_
//     quick_panel_     swipe-down overlay, drawn above everything
//
// The overlay is a sibling of the scene views rather than a scene of its own:
// opening the quick panel must not tear down the scene underneath, which is the
// whole point of the OS-shell model described in docs/rich-ui/10-os-shell.md.
class RichUiDisplay : public SpiLcdDisplay {
public:
    RichUiDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                  int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                  bool swap_xy);
    ~RichUiDisplay() override;

    void SetupUI() override;
    void SetScene(UiScene scene) override;
    void SetTimeInfo(const UiTimeInfo& info) override;
    void SetWeatherInfo(const UiWeatherInfo& info) override;
    void SetActivationInfo(const UiActivationInfo& info) override;
    void SetUpgradeProgress(int percent, size_t bytes_per_sec) override;
    void SetNetworkInfo(const std::string& ssid, bool connected) override;
    void SetSpeakingActive(bool active) override;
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

    bool InjectTouchGesture(const std::vector<UiTouchPoint>& points, int step_delay_ms,
                            int hold_ms) override;
    std::string DescribeUiState() const override;

private:
    // --- construction -----------------------------------------------------
    void BuildStatusBar();
    void BuildMainView();
    void BuildAmbientView();
    void BuildSystemView();
    void BuildToast();
    void BuildLowBatteryPopup();
    void BuildQuickPanel();
    void BuildAvatar(lv_obj_t* parent);
    void BuildConversationEffects();
    void BuildWeatherParticles();
    void ApplyScene();
    void ApplyFonts();
    void UpdateBubbleVisibility();
    void UpdateSubtitleLabels();
    void UpdateAmbientLabels();
    void UpdateSystemLabels();
    void UpdateStatusBarLabels();
    void TickEffects();
    void TickAvatar();
    bool IsCompactScene() const;
    void AppendAssistantSentence(const std::string& sentence);
    void FadeInScene(lv_obj_t* view);
    void FadeOutHint();
    lv_obj_t* CreateLayer(lv_obj_t* parent);
    lv_obj_t* CreateLabel(lv_obj_t* parent, uint32_t color);
    void SetSceneTitle(const char* title, const char* detail, const char* hint);

    // --- hardware bridges used by the quick panel -------------------------
    void ApplyBrightness(int percent);
    void ApplyVolume(int percent);
    void ApplyMute(bool muted);
    int ReadBrightness() const;
    int ReadVolume() const;

    static void GeneralClickEvent(lv_event_t* event);
    static void WeatherCardClickEvent(lv_event_t* event);
    static void AvatarClickEvent(lv_event_t* event);
    static void UiTimerCallback(lv_timer_t* timer);
    static void InjectReadCallback(lv_indev_t* indev, lv_indev_data_t* data);

    lv_obj_t* root_ = nullptr;
    lv_obj_t* main_view_ = nullptr;
    lv_obj_t* ambient_view_ = nullptr;
    lv_obj_t* system_view_ = nullptr;
    lv_obj_t* status_bar_ = nullptr;
    lv_obj_t* toast_ = nullptr;

    // Synthetic input device used by InjectTouchGesture(). It is created lazily
    // and never registered as the primary pointer, so a real finger keeps
    // working while the host drives a gesture.
    lv_indev_t* inject_indev_ = nullptr;
    std::vector<UiTouchPoint> inject_points_;
    size_t inject_index_ = 0;
    int inject_hold_ticks_ = 0;
    bool inject_pressed_ = false;
    bool inject_released_ = false;

    std::unique_ptr<AvatarWidget> avatar_;
    std::unique_ptr<WeatherIconWidget> ambient_weather_icon_;
    std::unique_ptr<QuickPanel> quick_panel_;
    esp_lcd_touch_handle_t touch_ = nullptr;
    lv_indev_t* touch_indev_ = nullptr;
    lv_timer_t* ui_timer_ = nullptr;

    // Status bar
    lv_obj_t* bar_left_label_ = nullptr;
    lv_obj_t* bar_clock_label_ = nullptr;
    lv_obj_t* bar_volume_label_ = nullptr;
    lv_obj_t* bar_drag_hint_ = nullptr;

    // Conversation view
    lv_obj_t* main_title_label_ = nullptr;
    lv_obj_t* main_detail_label_ = nullptr;
    lv_obj_t* main_hint_label_ = nullptr;
    lv_obj_t* user_bubble_ = nullptr;
    lv_obj_t* user_text_label_ = nullptr;
    lv_obj_t* assistant_bubble_ = nullptr;
    lv_obj_t* assistant_text_label_ = nullptr;
    lv_obj_t* pulse_ring_ = nullptr;
    std::array<lv_obj_t*, 5> wave_bars_{};
    std::array<lv_obj_t*, 3> thinking_dots_{};

    // Ambient view
    lv_obj_t* ambient_clock_label_ = nullptr;
    lv_obj_t* ambient_date_label_ = nullptr;
    lv_obj_t* ambient_city_label_ = nullptr;
    lv_obj_t* ambient_condition_label_ = nullptr;
    lv_obj_t* ambient_weather_label_ = nullptr;
    lv_obj_t* ambient_high_label_ = nullptr;
    lv_obj_t* ambient_low_label_ = nullptr;
    lv_obj_t* ambient_humidity_label_ = nullptr;
    lv_obj_t* ambient_avatar_bubble_ = nullptr;
    // The mini robot in ambient mode is animated too: it blinks, looks around and
    // cycles through a few expressions, so the idle screen does not look frozen.
    std::array<lv_obj_t*, 2> mini_eyes_{};
    lv_obj_t* mini_mouth_ = nullptr;
    lv_obj_t* mini_left_blush_ = nullptr;
    lv_obj_t* mini_right_blush_ = nullptr;
    lv_obj_t* mini_left_brow_ = nullptr;
    lv_obj_t* mini_right_brow_ = nullptr;
    int mini_next_blink_tick_ = 30;
    int mini_blink_end_tick_ = -1;
    int mini_next_mood_tick_ = 60;
    int mini_mood_ = 0;
    void TickMiniAvatar(int tick);
    void ApplyMiniMood(int mood);
    lv_obj_t* ambient_hint_label_ = nullptr;
    lv_obj_t* ambient_mini_avatar_ = nullptr;
    lv_obj_t* ambient_weather_card_ = nullptr;
    std::array<lv_obj_t*, 12> weather_particles_{};

    // System view
    lv_obj_t* system_icon_label_ = nullptr;
    lv_obj_t* system_title_label_ = nullptr;
    lv_obj_t* system_message_label_ = nullptr;
    lv_obj_t* system_code_label_ = nullptr;
    lv_obj_t* system_progress_ = nullptr;
    lv_obj_t* system_progress_label_ = nullptr;

    UiScene scene_ = UiScene::kBoot;
    UiTimeInfo time_;
    UiWeatherInfo weather_;
    UiActivationInfo activation_;
    std::string status_text_;
    std::string notification_text_;
    std::string user_text_;
    std::string assistant_text_;
    std::deque<std::string> assistant_lines_;
    std::string emotion_ = "neutral";
    std::string network_ssid_;
    bool network_connected_ = false;
    bool speaking_active_ = false;
    bool subtitle_hidden_ = false;
    bool night_mode_ = false;
    // Brightness to restore when night mode is switched off. Captured at the
    // moment night mode engaged, so toggling never loses the user's setting.
    int brightness_before_night_ = 0;
    int upgrade_percent_ = -1;
    size_t upgrade_speed_ = 0;
    int animation_phase_ = 0;
    int64_t notification_deadline_us_ = 0;

    // Weather refresh cooldown, so repeated taps cannot spam Open-Meteo.
    int64_t last_weather_refresh_us_ = 0;

    // Ambient hint fade-out deadline; 0 means "not scheduled".
    int64_t ambient_hint_deadline_us_ = 0;
    bool ambient_hint_visible_ = false;

    // Last values pushed into the status bar / quick panel, to avoid redundant
    // LVGL work on every 1 s status tick.
    int last_brightness_ = -1;
    int last_volume_ = -1;
    // Level to restore when unmuting, captured at the moment mute was engaged.
    int saved_volume_ = 0;
    int last_battery_level_ = -1;
    bool last_charging_ = false;
    bool last_muted_ = false;
    // Volume icon x-offset; changes when there is no battery to show, so the icon
    // does not leave an empty slot on the right of the bar.
    int last_volume_offset_ = -50;
    std::string last_ssid_;
};

}  // namespace richui
