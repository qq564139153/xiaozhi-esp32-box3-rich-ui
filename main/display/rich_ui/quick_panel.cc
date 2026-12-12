#include "quick_panel.h"

#include "ui_theme.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <material_symbols.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#define TAG "RichQuickPanel"

// The generated fonts and the built-in fonts have external C++ linkage in the
// global namespace; declaring them inside `richui` would look for
// `richui::rich_ui_font_16` and fail to link.
LV_FONT_DECLARE(rich_ui_font_16);
LV_FONT_DECLARE(rich_ui_font_12);
LV_FONT_DECLARE(BUILTIN_ICON_FONT);
LV_FONT_DECLARE(BUILTIN_TEXT_FONT);

namespace richui {
namespace {

// Panel layout, in panel-local coordinates:
//   0..30    grab strip -- the only area that starts a drag
//   36..     header row: clock, Wi-Fi, battery
//   64..     toggle row
//   128..    brightness row
//   156..    volume row
//   182..    footer hint
constexpr int kHeaderY = 36;
constexpr int kGrabStripHeight = 30;
constexpr int kToggleRowY = 64;
constexpr int kToggleSize = 52;
constexpr int kToggleGap = 8;
constexpr int kBrightnessRowY = 128;
constexpr int kVolumeRowY = 156;
constexpr int kFooterY = 182;
constexpr int kSnapThreshold = 40;
constexpr int kSnapVelocity = 350;  // px/s

lv_obj_t* CreateObject(lv_obj_t* parent) {
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    return object;
}

void StylePanel(lv_obj_t* obj, uint32_t color, int radius, lv_opa_t opacity = LV_OPA_COVER) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, opacity, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void StyleText(lv_obj_t* obj, uint32_t color, const lv_font_t* font) {
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(obj, font, 0);
}

int Clamp(int value, int low, int high) { return std::max(low, std::min(high, value)); }

}  // namespace

QuickPanel::~QuickPanel() { Destroy(); }

void QuickPanel::Create(lv_obj_t* parent, int width, int height) {
    Destroy();
    width_ = width;
    height_ = height;
    panel_height_ = std::min(kQuickPanelHeight, height - 24);

    BuildScrim(parent);
    BuildPanel(parent);
    Close();
}

void QuickPanel::Destroy() {
    scrim_ = nullptr;
    panel_ = nullptr;
    gesture_target_ = nullptr;
    handle_ = nullptr;
    clock_label_ = nullptr;
    battery_label_ = nullptr;
    wifi_label_ = nullptr;
    toggle_pills_.fill(nullptr);
    toggle_icons_.fill(nullptr);
    toggle_captions_.fill(nullptr);
    toggle_count_ = 0;
    brightness_slider_ = nullptr;
    brightness_label_ = nullptr;
    volume_slider_ = nullptr;
    volume_label_ = nullptr;
}

void QuickPanel::BuildScrim(lv_obj_t* parent) {
    // The scrim is a sibling of the panel and covers the whole screen. It is
    // click-through when closed and only swallows taps while the panel is open,
    // so the scene underneath keeps receiving input in the normal case.
    scrim_ = CreateObject(parent);
    lv_obj_set_size(scrim_, width_, height_);
    lv_obj_set_pos(scrim_, 0, 0);
    lv_obj_set_style_bg_color(scrim_, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(scrim_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(scrim_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(scrim_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scrim_, ScrimEvent, LV_EVENT_CLICKED, this);
}

void QuickPanel::BuildPanel(lv_obj_t* parent) {
    panel_ = CreateObject(parent);
    lv_obj_set_size(panel_, width_, panel_height_);
    lv_obj_set_pos(panel_, 0, -panel_height_);
    lv_obj_set_style_bg_color(panel_, lv_color_hex(kBgTop), 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel_, 0, 0);
    lv_obj_set_style_border_width(panel_, 0, 0);
    lv_obj_set_style_pad_all(panel_, 0, 0);
    lv_obj_set_style_bg_grad_color(panel_, lv_color_hex(kBgDeep), 0);
    lv_obj_set_style_bg_grad_dir(panel_, LV_GRAD_DIR_VER, 0);
    // A soft bottom edge separates the panel from the dimmed scene.
    lv_obj_set_style_shadow_width(panel_, 24, 0);
    lv_obj_set_style_shadow_color(panel_, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(panel_, LV_OPA_60, 0);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);

    BuildHeader(panel_);
    BuildQuickToggles(panel_);
    BuildSliders(panel_);
    BuildFooter(panel_);

    // The panel owns pointer input for its whole area. Its children that are
    // meant to be tapped (the toggle pills) keep their own clickable flag, so
    // their clicks still work; the sliders are deliberately not clickable and are
    // driven from the panel's handler so a vertical swipe can close the panel.
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(panel_, PanelGestureEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(panel_, PanelGestureEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(panel_, PanelGestureEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(panel_, PanelGestureEvent, LV_EVENT_PRESS_LOST, this);
}

void QuickPanel::BuildHeader(lv_obj_t* parent) {
    // The header strip is the panel's own drag handle. Attaching the gesture to
    // the whole panel did not work: the sliders and toggle pills are clickable
    // children that consume the press, so a swipe that started on them never
    // reached the panel. A dedicated strip with a visible grabber is also the
    // convention users already know from phone control centres.
    lv_obj_t* grab = CreateObject(parent);
    lv_obj_set_pos(grab, 0, 0);
    lv_obj_set_size(grab, width_, kGrabStripHeight);
    lv_obj_set_style_bg_opa(grab, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(grab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(grab, PanelGestureEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(grab, PanelGestureEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(grab, PanelGestureEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(grab, PanelGestureEvent, LV_EVENT_PRESS_LOST, this);

    handle_ = CreateObject(grab);
    lv_obj_set_size(handle_, 44, 4);
    lv_obj_align(handle_, LV_ALIGN_TOP_MID, 0, 4);
    StylePanel(handle_, kPanelStroke, 2);
    // The grabber is decoration: it must not swallow the press meant for the
    // strip, or the drag starts on the wrong object and never reaches the panel.
    lv_obj_remove_flag(handle_, LV_OBJ_FLAG_CLICKABLE);

    clock_label_ = lv_label_create(parent);
    StyleText(clock_label_, kTextPrimary, &rich_ui_font_16);
    lv_label_set_text(clock_label_, "--:--");
    lv_obj_set_pos(clock_label_, 12, kHeaderY);

    wifi_label_ = lv_label_create(parent);
    StyleText(wifi_label_, kTextSecondary, &BUILTIN_ICON_FONT);
    lv_label_set_text(wifi_label_, MATERIAL_SYMBOLS_WIFI_OFF);
    lv_obj_set_pos(wifi_label_, 210, kHeaderY);

    battery_label_ = lv_label_create(parent);
    StyleText(battery_label_, kTextSecondary, &BUILTIN_ICON_FONT);
    lv_label_set_text(battery_label_, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_ALERT);
    lv_obj_set_pos(battery_label_, 240, kHeaderY);
    // 电池标签创建后立即隐藏，只有 SetBatteryState(true, ...) 真正送来读数才显示。
    // 上面那个字形只是「有数据」路径的占位；把它留在可见状态，会让完全没有电池的
    // 板子（BOX-3）在这里画出一个告警电池图标，而状态栏那一格是空的——
    // 同一件事实在两个地方给出了相反的画面。
    lv_obj_add_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t* QuickPanel::CreateToggle(lv_obj_t* parent, int x, int y, const char* icon,
                                   const char* caption, bool active, lv_obj_t** icon_out,
                                   lv_obj_t** caption_out, lv_obj_t** pill_out) {
    lv_obj_t* pill = CreateObject(parent);
    lv_obj_set_pos(pill, x, y);
    lv_obj_set_size(pill, kToggleSize, kToggleSize);
    StylePanel(pill, active ? kPanelRaised : kPanel, 14);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(active ? kMint : kPanelStroke), 0);
    lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* icon_label = lv_label_create(pill);
    StyleText(icon_label, active ? kMint : kTextSecondary, &BUILTIN_ICON_FONT);
    lv_label_set_text(icon_label, icon);
    lv_obj_align(icon_label, LV_ALIGN_TOP_MID, 0, 8);

    lv_obj_t* caption_label = lv_label_create(pill);
    StyleText(caption_label, active ? kTextPrimary : kTextTertiary, &rich_ui_font_12);
    lv_label_set_text(caption_label, caption);
    lv_obj_align(caption_label, LV_ALIGN_BOTTOM_MID, 0, -7);

    if (pill_out != nullptr) {
        *pill_out = pill;
    }
    if (icon_out != nullptr) {
        *icon_out = icon_label;
    }
    if (caption_out != nullptr) {
        *caption_out = caption_label;
    }
    return pill;
}

void QuickPanel::BuildQuickToggles(lv_obj_t* parent) {
    struct Spec {
        ToggleKind kind;
        const char* icon;
        const char* caption;
        bool active;
    };
    // 按显示顺序列出；「雷达聊天」只在被允许时才出现。
    std::array<Spec, kMaxToggles> specs{};
    int count = 0;
    specs[count++] = {ToggleKind::kMute, MATERIAL_SYMBOLS_VOLUME_OFF, "静音", muted_};
    specs[count++] = {ToggleKind::kNight, MATERIAL_SYMBOLS_BRIGHTNESS_6, "夜灯", night_mode_};
    if (radar_chat_supported_) {
        specs[count++] = {ToggleKind::kRadarChat, MATERIAL_SYMBOLS_CHAT_BUBBLE, "雷达聊天",
                          radar_chat_};
    }
    specs[count++] = {ToggleKind::kRefresh, MATERIAL_SYMBOLS_REFRESH, "刷新", false};
    specs[count++] = {ToggleKind::kClose, MATERIAL_SYMBOLS_CLOSE, "收起", false};
    toggle_count_ = count;

    const int total = kToggleSize * count + kToggleGap * (count - 1);
    const int start_x = (width_ - total) / 2;

    for (int i = 0; i < count; ++i) {
        const int x = start_x + i * (kToggleSize + kToggleGap);
        toggle_kinds_[i] = specs[i].kind;
        toggle_pills_[i] = CreateToggle(parent, x, kToggleRowY, specs[i].icon, specs[i].caption,
                                        specs[i].active, &toggle_icons_[i],
                                        &toggle_captions_[i], nullptr);
        // 同一个处理函数服务所有开关，事件里按对象找回位置，再按 toggle_kinds_ 分发。
        lv_obj_add_event_cb(toggle_pills_[i], ToggleEvent, LV_EVENT_CLICKED, this);
    }
}

int QuickPanel::SlotOf(ToggleKind kind) const {
    for (int i = 0; i < toggle_count_; ++i) {
        if (toggle_kinds_[i] == kind) {
            return i;
        }
    }
    return -1;
}

void QuickPanel::ApplyToggleStyle(int slot, bool active) {
    if (slot < 0 || slot >= toggle_count_ || toggle_pills_[slot] == nullptr) {
        return;
    }
    lv_obj_set_style_border_color(toggle_pills_[slot], lv_color_hex(active ? kMint : kPanelStroke),
                                  0);
    lv_obj_set_style_bg_color(toggle_pills_[slot], lv_color_hex(active ? kPanelRaised : kPanel), 0);
    lv_obj_set_style_text_color(toggle_icons_[slot],
                                lv_color_hex(active ? kMint : kTextSecondary), 0);
    lv_obj_set_style_text_color(toggle_captions_[slot],
                                lv_color_hex(active ? kTextPrimary : kTextTertiary), 0);
}

void QuickPanel::SetRadarChat(bool on) {
    radar_chat_ = on;
    ApplyToggleStyle(SlotOf(ToggleKind::kRadarChat), on);
}
void QuickPanel::BuildSliders(lv_obj_t* parent) {
    const int label_x = 14;
    const int slider_x = 60;
    const int slider_w = width_ - slider_x - 56;

    lv_obj_t* brightness_icon = lv_label_create(parent);
    StyleText(brightness_icon, kTextSecondary, &BUILTIN_ICON_FONT);
    lv_label_set_text(brightness_icon, MATERIAL_SYMBOLS_BRIGHTNESS_6);
    lv_obj_set_pos(brightness_icon, label_x, kBrightnessRowY);

    brightness_slider_ = lv_slider_create(parent);
    lv_obj_set_pos(brightness_slider_, slider_x, kBrightnessRowY + 8);
    lv_obj_set_size(brightness_slider_, slider_w, 8);
    lv_slider_set_range(brightness_slider_, 5, 100);
    lv_slider_set_value(brightness_slider_, 75, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(kPanelRaised), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(brightness_slider_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(kAmber), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(brightness_slider_, lv_color_hex(kAmber), LV_PART_KNOB);
    lv_obj_set_style_pad_all(brightness_slider_, 0, LV_PART_KNOB);
    lv_obj_set_style_width(brightness_slider_, 12, LV_PART_KNOB);
    lv_obj_set_style_height(brightness_slider_, 12, LV_PART_KNOB);
    lv_obj_add_event_cb(brightness_slider_, SliderEvent, LV_EVENT_VALUE_CHANGED, this);
    AttachSliderDragForwarding(brightness_slider_);

    brightness_label_ = lv_label_create(parent);
    StyleText(brightness_label_, kTextSecondary, &rich_ui_font_12);
    lv_label_set_text(brightness_label_, "75%");
    lv_obj_set_pos(brightness_label_, width_ - 44, kBrightnessRowY + 2);

    lv_obj_t* volume_icon = lv_label_create(parent);
    StyleText(volume_icon, kTextSecondary, &BUILTIN_ICON_FONT);
    lv_label_set_text(volume_icon, MATERIAL_SYMBOLS_VOLUME_UP);
    lv_obj_set_pos(volume_icon, label_x, kVolumeRowY);

    volume_slider_ = lv_slider_create(parent);
    lv_obj_set_pos(volume_slider_, slider_x, kVolumeRowY + 8);
    lv_obj_set_size(volume_slider_, slider_w, 8);
    lv_slider_set_range(volume_slider_, 0, 100);
    lv_slider_set_value(volume_slider_, 70, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(volume_slider_, lv_color_hex(kPanelRaised), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(volume_slider_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(volume_slider_, lv_color_hex(kMint), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(volume_slider_, lv_color_hex(kMint), LV_PART_KNOB);
    lv_obj_set_style_pad_all(volume_slider_, 0, LV_PART_KNOB);
    lv_obj_set_style_width(volume_slider_, 12, LV_PART_KNOB);
    lv_obj_set_style_height(volume_slider_, 12, LV_PART_KNOB);
    lv_obj_add_event_cb(volume_slider_, SliderEvent, LV_EVENT_VALUE_CHANGED, this);
    AttachSliderDragForwarding(volume_slider_);

    volume_label_ = lv_label_create(parent);
    StyleText(volume_label_, kTextSecondary, &rich_ui_font_12);
    lv_label_set_text(volume_label_, "70%");
    lv_obj_set_pos(volume_label_, width_ - 44, kVolumeRowY + 2);
}

void QuickPanel::BuildFooter(lv_obj_t* parent) {
    lv_obj_t* hint = lv_label_create(parent);
    StyleText(hint, kTextTertiary, &rich_ui_font_12);
    lv_label_set_text(hint, "上滑收起");
    lv_obj_set_pos(hint, 0, kFooterY);
    lv_obj_set_width(hint, width_);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
}

void QuickPanel::AttachGestureTarget(lv_obj_t* target) {
    if (target == nullptr) {
        return;
    }
    gesture_target_ = target;
    lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(target, PanelGestureEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(target, PanelGestureEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(target, PanelGestureEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(target, PanelGestureEvent, LV_EVENT_PRESS_LOST, this);
}


void QuickPanel::AttachSliderDragForwarding(lv_obj_t* slider) {
    if (slider == nullptr) {
        return;
    }
    // Sliders stay ordinary LVGL sliders; the panel closes through its own grab
    // strip, so no control shares a gesture with a slider.
    //
    // The visual track is only 8 px tall, which is far below the 44 px minimum
    // touch target and made the slider feel unresponsive: a press a few pixels
    // off the track landed on the panel instead. Extending the click area
    // vertically keeps the thin look while giving a finger something to hit.
    lv_obj_set_ext_click_area(slider, 14);
    lv_obj_add_flag(slider, LV_OBJ_FLAG_CLICKABLE);
}

void QuickPanel::SliderDragEvent(lv_event_t* event) {
    auto* self = static_cast<QuickPanel*>(lv_event_get_user_data(event));
    if (self == nullptr || self->panel_ == nullptr) {
        return;
    }
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_point_t vector;
    lv_indev_get_vect(indev, &vector);

    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSING) {
        // Only take over once the movement is clearly vertical; otherwise the
        // slider keeps normal horizontal behaviour.
        if (LV_ABS(vector.y) <= LV_ABS(vector.x)) {
            return;
        }
        if (!self->dragging_) {
            self->dragging_ = true;
            self->drag_start_y_ = point.y;
            self->drag_start_panel_y_ = 0;  // sliders only exist while open
            self->drag_velocity_ = 0;
            self->last_drag_y_ = point.y;
            self->last_drag_us_ = esp_timer_get_time();
        }
        const int delta = point.y - self->drag_start_y_;
        const int target = Clamp(delta, -self->panel_height_, 0);
        lv_obj_set_y(self->panel_, target);
        const int64_t now = esp_timer_get_time();
        const int64_t dt = now - self->last_drag_us_;
        if (dt > 0) {
            self->drag_velocity_ =
                static_cast<int32_t>((point.y - self->last_drag_y_) * 1000000 / dt);
        }
        self->last_drag_y_ = point.y;
        self->last_drag_us_ = now;
        return;
    }

    if (code == LV_EVENT_RELEASED && self->dragging_) {
        self->dragging_ = false;
        self->swipe_tap_guard_until_us_ = esp_timer_get_time() + 250 * 1000;
        const int current = lv_obj_get_y(self->panel_);
        const int revealed = self->panel_height_ + current;
        const bool flick_down = self->drag_velocity_ > kSnapVelocity;
        const bool flick_up = self->drag_velocity_ < -kSnapVelocity;
        if (flick_down || (!flick_up && revealed > self->panel_height_ / 4)) {
            self->Open();
        } else {
            self->Close();
        }
    }
}

void QuickPanel::SetBrightness(int percent) {
    if (brightness_slider_ == nullptr || dragging_) {
        return;
    }
    const int value = Clamp(percent, 5, 100);
    lv_slider_set_value(brightness_slider_, value, LV_ANIM_OFF);
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%d%%", value);
    lv_label_set_text(brightness_label_, buffer);
}

void QuickPanel::SetVolume(int percent) {
    if (volume_slider_ == nullptr || dragging_) {
        return;
    }
    const int value = Clamp(percent, 0, 100);
    lv_slider_set_value(volume_slider_, value, LV_ANIM_OFF);
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%d%%", value);
    lv_label_set_text(volume_label_, buffer);
    // Mute and volume describe the same hardware state, so keep the toggle in
    // sync when the level is changed from anywhere else (or by the mute path).
    SetMuted(value == 0);
}

void QuickPanel::SetMuted(bool muted) {
    muted_ = muted;
    if (toggle_pills_[0] == nullptr) {
        return;
    }
    lv_obj_set_style_border_color(toggle_pills_[0], lv_color_hex(muted ? kMint : kPanelStroke), 0);
    lv_obj_set_style_bg_color(toggle_pills_[0], lv_color_hex(muted ? kPanelRaised : kPanel), 0);
    lv_obj_set_style_text_color(toggle_icons_[0], lv_color_hex(muted ? kMint : kTextSecondary), 0);
    lv_label_set_text(toggle_icons_[0],
                      muted ? MATERIAL_SYMBOLS_VOLUME_OFF : MATERIAL_SYMBOLS_VOLUME_UP);
}

void QuickPanel::SetClockText(const char* text) {
    if (clock_label_ != nullptr && text != nullptr) {
        lv_label_set_text(clock_label_, text);
    }
}

void QuickPanel::SetWifiState(bool connected, const std::string& ssid) {
    wifi_connected_ = connected;
    ssid_ = ssid;
    if (wifi_label_ == nullptr) {
        return;
    }
    lv_label_set_text(wifi_label_, connected ? MATERIAL_SYMBOLS_WIFI : MATERIAL_SYMBOLS_WIFI_OFF);
    lv_obj_set_style_text_color(wifi_label_, lv_color_hex(connected ? kMint : kTextTertiary), 0);
}

void QuickPanel::SetBatteryState(bool valid, int level, bool charging) {
    battery_valid_ = valid;
    battery_level_ = level;
    battery_charging_ = charging;
    UpdateBatteryLabel();
}

bool QuickPanel::BatterySlotVisible() const {
    return battery_label_ != nullptr && !lv_obj_has_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);
}

void QuickPanel::UpdateBatteryLabel() {
    if (battery_label_ == nullptr) {
        return;
    }
    if (!battery_valid_) {
        // This board reports no battery at all: ESP32-S3-BOX-3 has no fuel gauge
        // and no divider on the battery rail, so Board::GetBatteryLevel() returns
        // false. Drawing the "battery alert" glyph in that case looked like a
        // clipped/broken icon rather than a deliberate state, so the slot is
        // hidden entirely.
        lv_obj_add_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);

    const char* icon = nullptr;
    if (battery_charging_) {
        icon = MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_BOLT;
    } else {
        const char* levels[] = {
            MATERIAL_SYMBOLS_BATTERY_ANDROID_0,         MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_1,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_2,   MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_3,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_4,   MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_5,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_6,   MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_FULL,
        };
        int index = battery_level_ <= 0
                        ? 0
                        : (battery_level_ >= 100 ? 7 : 1 + ((battery_level_ - 1) * 6 / 99));
        index = Clamp(index, 0, 7);
        icon = levels[index];
    }
    lv_label_set_text(battery_label_, icon);
    lv_obj_set_style_text_color(battery_label_, lv_color_hex(kTextSecondary), 0);
}

void QuickPanel::AnimateTo(int target_y, bool opened) {
    if (panel_ == nullptr) {
        return;
    }
    // `open_` is owned exclusively by Open() and Close(); this helper only moves
    // the pixels. Having it write the flag as well caused the state and the
    // screen to disagree whenever an animation outlived the call that started it.
    (void)opened;
    panel_y_ = target_y;
    dragging_ = false;
    drag_velocity_ = 0;

    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, panel_);
    lv_anim_set_values(&anim, lv_obj_get_y(panel_), target_y);
    lv_anim_set_duration(&anim, 180);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, [](void* obj, int32_t value) {
        lv_obj_set_y(static_cast<lv_obj_t*>(obj), value);
    });
    lv_anim_start(&anim);

    if (scrim_ != nullptr) {
        lv_anim_t scrim_anim;
        lv_anim_init(&scrim_anim);
        lv_anim_set_var(&scrim_anim, scrim_);
        lv_anim_set_values(&scrim_anim,
                           static_cast<int32_t>(lv_obj_get_style_bg_opa(scrim_, LV_PART_MAIN)),
                           opened ? static_cast<int32_t>(LV_OPA_50)
                                  : static_cast<int32_t>(LV_OPA_TRANSP));
        lv_anim_set_duration(&scrim_anim, 180);
        lv_anim_set_exec_cb(&scrim_anim, [](void* obj, int32_t value) {
            lv_obj_set_style_bg_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), 0);
        });
        lv_anim_start(&scrim_anim);
        if (opened) {
            lv_obj_remove_flag(scrim_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void QuickPanel::RaiseAbove() {
    if (panel_ == nullptr) {
        return;
    }
    if (scrim_ != nullptr) {
        lv_obj_move_foreground(scrim_);
    }
    lv_obj_move_foreground(panel_);
}

void QuickPanel::Open() {
    if (panel_ == nullptr) {
        return;
    }
    // No `open_` early-return: a drag that ends just short of the threshold can
    // leave `open_` true while the panel is visually still travelling, and the
    // next open must still snap it fully down. Open() is idempotent apart from
    // restarting the animation, which is the desired behaviour.
    lv_anim_delete(panel_, nullptr);
    if (scrim_ != nullptr) {
        lv_anim_delete(scrim_, nullptr);
    }
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    RaiseAbove();
    open_ = true;
    opened_at_us_ = esp_timer_get_time();
    AnimateTo(0, true);
}

void QuickPanel::Close() {
    if (panel_ == nullptr) {
        return;
    }
    // Cancel any in-flight animation, then set the closed state directly. An
    // earlier version animated the close and relied on the animation's final
    // keyframe; a scene change arriving during the animation could leave `open_`
    // true and the panel visible again, so closing is now immediate and the
    // panel is explicitly hidden.
    lv_anim_delete(panel_, nullptr);
    if (scrim_ != nullptr) {
        lv_anim_delete(scrim_, nullptr);
    }
    open_ = false;
    opened_at_us_ = 0;
    panel_y_ = -panel_height_;
    dragging_ = false;
    lv_obj_set_y(panel_, -panel_height_);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    if (scrim_ != nullptr) {
        lv_obj_add_flag(scrim_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_opa(scrim_, LV_OPA_TRANSP, 0);
    }
}

void QuickPanel::Toggle() {
    if (open_) {
        Close();
    } else {
        Open();
    }
}

int QuickPanel::CurrentY() const {
    return panel_ != nullptr ? lv_obj_get_y(panel_) : -panel_height_;
}

bool QuickPanel::JustOpened() const {
    if (opened_at_us_ == 0) {
        return false;
    }
    return esp_timer_get_time() - opened_at_us_ < 400 * 1000;
}

bool QuickPanel::ConsumeSwipeTapGuard() {    if (swipe_tap_guard_until_us_ == 0) {
        return false;
    }
    if (esp_timer_get_time() > swipe_tap_guard_until_us_) {
        swipe_tap_guard_until_us_ = 0;
        return false;
    }
    // Consume once: a genuine second tap right after the swipe still works.
    swipe_tap_guard_until_us_ = 0;
    return true;
}

void QuickPanel::PanelGestureEvent(lv_event_t* event) {
    auto* self = static_cast<QuickPanel*>(lv_event_get_user_data(event));
    if (self == nullptr || self->panel_ == nullptr) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(event);
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    const int64_t now = esp_timer_get_time();

    // Which surface the press landed on decides what the gesture may do.
    //
    // Decided by *position* and the open flag, not by walking the object tree:
    // LVGL delivers the event to the deepest clickable child, and a parent-walk
    // gave the wrong answer once the panel was open. `open_` is the authority on
    // whether the panel is up; the y test only guards a drag in progress.
    const bool press_in_panel = self->open_ && point.y < self->panel_height_;
    const bool from_status_bar = !press_in_panel;

    // Sliders are ordinary LVGL sliders. Pointer routing is deliberately simple:
    // the panel closes via the dedicated grab strip at the top, so no control
    // has to share a drag gesture with a slider.
    ESP_LOGI(TAG, "gesture code=%d in_panel=%d from_bar=%d open=%d dragging=%d y=%d",
             static_cast<int>(code), press_in_panel ? 1 : 0, from_status_bar ? 1 : 0,
             self->open_ ? 1 : 0, self->dragging_ ? 1 : 0, point.y);

    switch (code) {
        case LV_EVENT_GESTURE: {
            // Fired by the panel (or bubbled from any child) when LVGL recognises
            // a directional flick. This is what makes "swipe up to close" work
            // even when the gesture starts on a slider.
            const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
            ESP_LOGI(TAG, "gesture dir=%d open=%d", static_cast<int>(dir), self->open_ ? 1 : 0);
            if (dir == LV_DIR_TOP && self->open_) {
                self->Close();
            } else if (dir == LV_DIR_BOTTOM && !self->open_) {
                self->Open();
            }
            return;
        }

        case LV_EVENT_PRESSED:
            if (from_status_bar ? self->open_ : !self->open_) {
                // Bar presses while open, and panel presses while closed, are
                // not drags: ignore them instead of starting a no-op gesture.
                self->dragging_ = false;
                return;
            }
            // Arm the tap guard as soon as a bar swipe begins, not on release:
            // the release that ends the swipe is delivered as a click to the
            // scene underneath, and that click started a conversation which then
            // closed the panel.
            self->swipe_tap_guard_until_us_ = esp_timer_get_time() + 600 * 1000;
            self->dragging_ = true;
            self->drag_start_y_ = point.y;
            // Anchor the baseline at the panel's resting position for the
            // current state rather than its live y: the open/close animation may
            // still be running, and a mid-flight y made the drag direction
            // inconsistent.
            self->drag_start_panel_y_ = self->open_ ? 0 : -self->panel_height_;
            self->last_drag_y_ = point.y;
            self->last_drag_us_ = now;
            self->drag_velocity_ = 0;
            if (!self->open_) {
                lv_obj_remove_flag(self->panel_, LV_OBJ_FLAG_HIDDEN);
                self->RaiseAbove();
            } else {
                // Re-anchor so a closing drag tracks the finger from wherever it
                // started, not from y=0. Without this the panel could only move
                // by the finger's travel measured from the very top of the panel,
                // so a swipe starting 20 px down barely moved it.
                self->drag_start_panel_y_ = lv_obj_get_y(self->panel_);
            }
            break;
        case LV_EVENT_PRESSING: {
            if (!self->dragging_) {
                return;
            }
            const int delta = point.y - self->drag_start_y_;
            int target = self->drag_start_panel_y_ + delta;
            // Only allow the panel to move within its own travel range.
            target = Clamp(target, -self->panel_height_, 0);
            lv_obj_set_y(self->panel_, target);

            if (self->scrim_ != nullptr) {
                const int revealed = self->panel_height_ + target;  // 0..panel_height
                const lv_opa_t opacity = static_cast<lv_opa_t>(
                    std::min<int>(LV_OPA_50, revealed * LV_OPA_50 / self->panel_height_));
                lv_obj_set_style_bg_opa(self->scrim_, opacity, 0);
                if (opacity > 0) {
                    lv_obj_remove_flag(self->scrim_, LV_OBJ_FLAG_HIDDEN);
                }
            }

            const int64_t dt = now - self->last_drag_us_;
            if (dt > 0) {
                // px per second; used to let a quick flick win over distance.
                self->drag_velocity_ = static_cast<int32_t>((point.y - self->last_drag_y_) * 1000000 / dt);
            }
            self->last_drag_y_ = point.y;
            self->last_drag_us_ = now;
            break;
        }

        case LV_EVENT_RELEASED:
        case LV_EVENT_PRESS_LOST: {
            if (!self->dragging_) {
                return;
            }
            self->dragging_ = false;
            // Arm the tap guard: the release that ends this swipe must not be
            // delivered as a click to whatever object the finger ended on.
            self->swipe_tap_guard_until_us_ = esp_timer_get_time() + 250 * 1000;
            const int current = lv_obj_get_y(self->panel_);
            // The surface that received the press decides the outcome, so the
            // rule is directional and unambiguous:
            //   started on the status bar  -> open (downward reveal)
            //   started inside the panel   -> close (upward dismiss)
            // The distance check only decides the "barely moved" case; a
            // decisive flick always wins.
            const bool flick_down = self->drag_velocity_ > kSnapVelocity;
            const bool flick_up = self->drag_velocity_ < -kSnapVelocity;
            bool should_open;
            if (from_status_bar) {
                should_open = flick_down || (!flick_up && current > -self->panel_height_ / 2);
            } else {
                should_open = !flick_up && (flick_down || current > -self->panel_height_ / 2);
                if (flick_up) {
                    should_open = false;
                }
            }
            ESP_LOGI(TAG, "release in_panel=%d current_y=%d velocity=%d should_open=%d",
                     press_in_panel ? 1 : 0, current, self->drag_velocity_, should_open ? 1 : 0);
            if (should_open) {
                self->Open();
            } else {
                self->Close();
            }
            break;
        }
        default:
            break;
    }
}

void QuickPanel::SliderEvent(lv_event_t* event) {
    auto* self = static_cast<QuickPanel*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    lv_obj_t* slider = lv_event_get_target_obj(event);
    const int value = lv_slider_get_value(slider);
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%d%%", value);

    if (slider == self->brightness_slider_) {
        lv_label_set_text(self->brightness_label_, buffer);
        if (self->on_brightness_) {
            self->on_brightness_(value);
        }
    } else if (slider == self->volume_slider_) {
        lv_label_set_text(self->volume_label_, buffer);
        if (self->on_volume_) {
            self->on_volume_(value);
        }
    }
}

void QuickPanel::ToggleEvent(lv_event_t* event) {
    auto* self = static_cast<QuickPanel*>(lv_event_get_user_data(event));
    if (self == nullptr) {
        return;
    }
    lv_obj_t* target = lv_event_get_target_obj(event);
    // 按对象身份找回位置：开关最多 5 个，比把指针塞进 user data 再释放更简单。
    int slot = -1;
    for (int i = 0; i < self->toggle_count_; ++i) {
        if (self->toggle_pills_[i] == target) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return;
    }

    switch (self->toggle_kinds_[slot]) {
        case ToggleKind::kMute:
            self->muted_ = !self->muted_;
            self->SetMuted(self->muted_);
            if (self->on_mute_) {
                self->on_mute_(self->muted_);
            }
            break;
        case ToggleKind::kNight:
            self->night_mode_ = !self->night_mode_;
            self->ApplyToggleStyle(slot, self->night_mode_);
            if (self->on_night_) {
                self->on_night_(self->night_mode_);
            }
            break;
        case ToggleKind::kRadarChat:
            // 先改界面再通知外部：外部要写 NVS，不能让点击反馈等它。
            self->radar_chat_ = !self->radar_chat_;
            self->ApplyToggleStyle(slot, self->radar_chat_);
            if (self->on_radar_chat_) {
                self->on_radar_chat_(self->radar_chat_);
            }
            break;
        case ToggleKind::kRefresh:
            if (self->on_refresh_) {
                self->on_refresh_();
            }
            break;
        case ToggleKind::kClose:
            self->Close();
            break;
    }
}

void QuickPanel::ScrimEvent(lv_event_t* event) {
    auto* self = static_cast<QuickPanel*>(lv_event_get_user_data(event));
    if (self != nullptr && self->open_) {
        self->Close();
    }
}

}  // namespace richui
