#include "rich_ui_display.h"

#include "application.h"
#include "assets/lang_config.h"
#include "audio_codec.h"
#include "avatar_config.h"
#include "board.h"
#include "lvgl_display/lvgl_font.h"
#include "standby/standby_service.h"
#include "ui_theme.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <material_symbols.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <utility>
#include <vector>

#define TAG "RichUiDisplay"

LV_FONT_DECLARE(BUILTIN_TEXT_FONT);
LV_FONT_DECLARE(BUILTIN_ICON_FONT);
LV_FONT_DECLARE(rich_ui_font_16);
LV_FONT_DECLARE(rich_ui_font_12);
LV_FONT_DECLARE(rich_ui_font_clock_48);
LV_FONT_DECLARE(rich_ui_font_clock_28);

namespace richui {
namespace {

constexpr int64_t kWeatherCooldownUs = 30LL * 1000 * 1000;
constexpr int64_t kAmbientHintLifetimeUs = 10LL * 1000 * 1000;
constexpr int kAmbientHintFadeMs = 400;

lv_color_t Color(uint32_t rgb) { return lv_color_hex(rgb); }

void StylePanel(lv_obj_t* obj, uint32_t color, int radius, lv_opa_t opacity = LV_OPA_COVER) {
    lv_obj_set_style_bg_color(obj, Color(color), 0);
    lv_obj_set_style_bg_opa(obj, opacity, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void StyleText(lv_obj_t* obj, uint32_t color, const lv_font_t* font) {
    lv_obj_set_style_text_color(obj, Color(color), 0);
    lv_obj_set_style_text_font(obj, font, 0);
}

// Weekday names for the ambient date line. Index matches tm_wday (Sunday = 0).
const char* WeekdayName(int weekday) {
    static const char* names[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
    if (weekday < 0 || weekday > 6) {
        return "";
    }
    return names[weekday];
}

}  // namespace

RichUiDisplay::RichUiDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                             int width, int height, int offset_x, int offset_y, bool mirror_x,
                             bool mirror_y, bool swap_xy)
    : SpiLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y,
                    swap_xy) {}

RichUiDisplay::~RichUiDisplay() {
    if (notification_timer_ != nullptr) {
        esp_timer_stop(notification_timer_);
    }
    if (touch_indev_ != nullptr) {
        lvgl_port_remove_touch(touch_indev_);
        touch_indev_ = nullptr;
    }

    DisplayLockGuard lock(this);
    if (ui_timer_ != nullptr) {
        lv_timer_delete(ui_timer_);
        ui_timer_ = nullptr;
    }
    avatar_.reset();
    ambient_weather_icon_.reset();
    quick_panel_.reset();
    if (root_ != nullptr) {
        lv_obj_del(root_);
    }
    root_ = nullptr;
    main_view_ = nullptr;
    ambient_view_ = nullptr;
    system_view_ = nullptr;
    status_bar_ = nullptr;
    toast_ = nullptr;

    // These labels are children of root_. Clear the inherited pointers so the
    // base-class destructors do not delete them a second time.
    container_ = nullptr;
    top_bar_ = nullptr;
    status_bar_ = nullptr;
    content_ = nullptr;
    side_bar_ = nullptr;
    bottom_bar_ = nullptr;
    network_label_ = nullptr;
    status_label_ = nullptr;
    notification_label_ = nullptr;
    mute_label_ = nullptr;
    battery_label_ = nullptr;
    low_battery_popup_ = nullptr;
    low_battery_label_ = nullptr;
}

lv_obj_t* RichUiDisplay::CreateLayer(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    return obj;
}

lv_obj_t* RichUiDisplay::CreateLabel(lv_obj_t* parent, uint32_t color) {
    lv_obj_t* label = lv_label_create(parent);
    StyleText(label, color, &rich_ui_font_16);
    lv_label_set_text(label, "");
    return label;
}

void RichUiDisplay::SetupUI() {
    if (setup_ui_called_) {
        ESP_LOGW(TAG, "SetupUI() called multiple times, skipping duplicate call");
        return;
    }

    Display::SetupUI();
    DisplayLockGuard lock(this);

    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, Color(kBgDeep), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &BUILTIN_TEXT_FONT, 0);
    lv_obj_set_style_text_color(screen, Color(kTextPrimary), 0);

    root_ = CreateLayer(screen);
    lv_obj_set_size(root_, width_, height_);
    lv_obj_align(root_, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(root_, Color(kBgTop), 0);
    lv_obj_set_style_bg_grad_color(root_, Color(kBgDeep), 0);
    lv_obj_set_style_bg_grad_dir(root_, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);

    BuildMainView();
    BuildAmbientView();
    BuildConversationEffects();
    BuildSystemView();
    BuildStatusBar();
    BuildToast();
    BuildLowBatteryPopup();
    BuildQuickPanel();

    ui_timer_ = lv_timer_create(UiTimerCallback, 100, this);
    ApplyFonts();
    ApplyScene();
    UpdateStatusBarLabels();
}

void RichUiDisplay::BuildStatusBar() {
    status_bar_ = CreateLayer(root_);
    lv_obj_set_pos(status_bar_, 0, 0);
    lv_obj_set_size(status_bar_, width_, kStatusBarHeight);
    lv_obj_set_style_bg_color(status_bar_, Color(kBgTop), 0);
    lv_obj_set_style_bg_opa(status_bar_, LV_OPA_80, 0);

    // Left: network icon, then either the brand, the SSID, or the city.
    network_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(network_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(network_label_, LV_ALIGN_LEFT_MID, 8, 0);

    bar_left_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(bar_left_label_, &rich_ui_font_12, 0);
    lv_obj_align(bar_left_label_, LV_ALIGN_LEFT_MID, 28, 0);

    // Centre: the clock is the one status item that is always useful, so it is
    // permanent rather than only shown while idle.
    bar_clock_label_ = CreateLabel(status_bar_, kTextPrimary);
    lv_obj_set_style_text_font(bar_clock_label_, &rich_ui_font_16, 0);
    lv_label_set_text(bar_clock_label_, "--:--");
    lv_obj_align(bar_clock_label_, LV_ALIGN_CENTER, 0, 0);

    // Right: volume/mute, then battery.
    bar_volume_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(bar_volume_label_, &BUILTIN_ICON_FONT, 0);
    lv_label_set_text(bar_volume_label_, MATERIAL_SYMBOLS_VOLUME_UP);
    lv_obj_align(bar_volume_label_, LV_ALIGN_RIGHT_MID, -50, 0);

    battery_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(battery_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(battery_label_, LV_ALIGN_RIGHT_MID, -8, 0);

    // Drag affordance: a small chevron in the bar signals that the bar is
    // swipeable. It sits below the icons so it never competes with them.
    bar_drag_hint_ = CreateLabel(status_bar_, kTextTertiary);
    lv_obj_set_style_text_font(bar_drag_hint_, &BUILTIN_ICON_FONT, 0);
    lv_label_set_text(bar_drag_hint_, MATERIAL_SYMBOLS_KEYBOARD_ARROW_DOWN);
    lv_obj_align(bar_drag_hint_, LV_ALIGN_CENTER, 52, 0);

    // status_label_ is required by LvglDisplay::ShowNotification(). It is kept
    // hidden: the rich UI shows state in the scene title, not the bar.
    status_label_ = CreateLabel(status_bar_, kTextPrimary);
    lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);

    // The bar's children must not consume pointer input. Labels are clickable by
    // default in LVGL, so without this the press landed on whichever label was
    // under the finger and the swipe-to-open gesture never reached the bar.
    lv_obj_t* bar_children[] = {network_label_, bar_left_label_, bar_clock_label_,
                                bar_volume_label_, battery_label_, bar_drag_hint_,
                                status_label_};
    for (lv_obj_t* child : bar_children) {
        if (child != nullptr) {
            lv_obj_remove_flag(child, LV_OBJ_FLAG_CLICKABLE);
        }
    }

    // LvglDisplay owns the notification timer; these labels must exist before it fires.
    notification_label_ = CreateLabel(root_, kTextPrimary);
    lv_obj_set_size(notification_label_, 292, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(notification_label_, Color(kPanelRaised), 0);
    lv_obj_set_style_bg_opa(notification_label_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(notification_label_, 12, 0);
    lv_obj_set_style_pad_all(notification_label_, 8, 0);
    lv_obj_set_style_border_width(notification_label_, 1, 0);
    lv_obj_set_style_border_color(notification_label_, Color(kPanelStroke), 0);
    lv_obj_set_style_text_align(notification_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(notification_label_, LV_LABEL_LONG_WRAP);
    lv_obj_align(notification_label_, LV_ALIGN_TOP_MID, 0, kStatusBarHeight + 6);
    lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildAvatar(lv_obj_t* parent) {
    avatar_ = std::make_unique<AvatarWidget>();
    // x/y place the 150x170 base box; the head lands near x=20,y=30 on screen
    // and the antenna stays clear of the 26 px status bar.
    avatar_->Create(parent, 4, 0, 0.90f);
    if (avatar_->root() != nullptr) {
        lv_obj_add_flag(avatar_->root(), LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(avatar_->root(), AvatarClickEvent, LV_EVENT_CLICKED, this);
    }
}

void RichUiDisplay::BuildConversationEffects() {
    // The pulse ring frames the head, and it is derived from the avatar's real
    // geometry rather than from hard-coded numbers. The previous fixed box
    // (8,20 116x100) did not share a centre with the scaled head, so the halo sat
    // visibly off to one side -- it looked crooked against the face.
    pulse_ring_ = CreateLayer(main_view_);
    int head_x = 8;
    int head_y = 20;
    int head_w = 116;
    int head_h = 100;
    int head_radius = 40;
    if (avatar_ != nullptr) {
        avatar_->HeadBounds(head_x, head_y, head_w, head_h);
        head_radius = avatar_->HeadCornerRadius();
        // Expand symmetrically about the head's centre. Adding the pad only to
        // the origin shifts the halo's centre by half the pad on each axis, which
        // is exactly the few pixels of skew that were still visible.
        const int pad = 5;
        head_x -= pad;
        head_y -= pad;
        head_w += pad * 2;
        head_h += pad * 2;
        // Grow the radius by the same pad so the halo keeps the head's
        // silhouette. Using head_h / 2 here produced a stadium shape around a
        // rounded-rectangle head, which read as two mismatched shapes.
        head_radius += pad;
    }
    lv_obj_set_pos(pulse_ring_, head_x, head_y);
    lv_obj_set_size(pulse_ring_, head_w, head_h);
    lv_obj_set_style_bg_opa(pulse_ring_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pulse_ring_, 2, 0);
    lv_obj_set_style_border_color(pulse_ring_, Color(kIndigo), 0);
    lv_obj_set_style_radius(pulse_ring_, head_radius, 0);
    lv_obj_add_flag(pulse_ring_, LV_OBJ_FLAG_HIDDEN);

    for (int i = 0; i < static_cast<int>(wave_bars_.size()); ++i) {
        wave_bars_[i] = CreateLayer(main_view_);
        lv_obj_set_pos(wave_bars_[i], 148 + i * 14, 60);
        lv_obj_set_size(wave_bars_[i], 6, 12 + (i % 3) * 7);
        StylePanel(wave_bars_[i], i % 2 == 0 ? kMint : kIndigo, 4);
        lv_obj_add_flag(wave_bars_[i], LV_OBJ_FLAG_HIDDEN);
    }

    for (int i = 0; i < static_cast<int>(thinking_dots_.size()); ++i) {
        thinking_dots_[i] = CreateLayer(main_view_);
        lv_obj_set_size(thinking_dots_[i], 9, 9);
        lv_obj_set_pos(thinking_dots_[i], 158 + i * 20, 64);
        StylePanel(thinking_dots_[i], kTextSecondary, LV_RADIUS_CIRCLE);
        lv_obj_add_flag(thinking_dots_[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void RichUiDisplay::BuildWeatherParticles() {
#if CONFIG_RICH_UI_RAIN_SNOW_FX
    for (int i = 0; i < static_cast<int>(weather_particles_.size()); ++i) {
        lv_obj_t* particle = CreateLayer(ambient_view_);
        lv_obj_set_size(particle, i % 3 == 0 ? 3 : 2, i % 3 == 0 ? 8 : 5);
        lv_obj_set_pos(particle, 8 + (i * 31) % 168, 15 + (i * 23) % 172);
        StylePanel(particle, i % 2 == 0 ? kIndigo : kTextSecondary, 2);
        lv_obj_add_flag(particle, LV_OBJ_FLAG_HIDDEN);
        weather_particles_[i] = particle;
    }
#endif
}

void RichUiDisplay::BuildMainView() {
    main_view_ = CreateLayer(root_);
    lv_obj_set_pos(main_view_, 0, kContentY);
    lv_obj_set_size(main_view_, width_, kContentHeight);
    lv_obj_set_style_bg_opa(main_view_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(main_view_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(main_view_, GeneralClickEvent, LV_EVENT_CLICKED, this);

    BuildAvatar(main_view_);

    main_title_label_ = CreateLabel(main_view_, kTextPrimary);
    lv_obj_set_pos(main_title_label_, 146, 16);
    lv_obj_set_width(main_title_label_, 166);
    lv_label_set_long_mode(main_title_label_, LV_LABEL_LONG_WRAP);

    main_detail_label_ = CreateLabel(main_view_, kTextSecondary);
    lv_obj_set_pos(main_detail_label_, 146, 46);
    lv_obj_set_width(main_detail_label_, 166);
    lv_label_set_long_mode(main_detail_label_, LV_LABEL_LONG_WRAP);

    main_hint_label_ = CreateLabel(main_view_, kTextTertiary);
    lv_obj_set_style_text_font(main_hint_label_, &rich_ui_font_12, 0);
    lv_obj_set_size(main_hint_label_, 296, LV_SIZE_CONTENT);
    lv_obj_align(main_hint_label_, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_style_text_align(main_hint_label_, LV_TEXT_ALIGN_CENTER, 0);

    // --- User bubble ------------------------------------------------------
    // The user and assistant lines live in separate bubbles. The previous
    // version stacked both labels inside one 66 px box, so the user line
    // (0..28) and the assistant line (12..54) overlapped and the second
    // assistant line was clipped.
    user_bubble_ = CreateLayer(main_view_);
    lv_obj_set_pos(user_bubble_, kBubbleX, kUserBubbleY);
    lv_obj_set_size(user_bubble_, kBubbleWidth, kUserBubbleHeight);
    StylePanel(user_bubble_, kPanel, 10, LV_OPA_90);
    lv_obj_set_style_border_width(user_bubble_, 1, 0);
    lv_obj_set_style_border_color(user_bubble_, Color(kIndigo), 0);
    lv_obj_set_style_pad_all(user_bubble_, 6, 0);

    user_text_label_ = CreateLabel(user_bubble_, kTextSecondary);
    lv_obj_set_width(user_text_label_, kBubbleWidth - 12);
    lv_label_set_long_mode(user_text_label_, LV_LABEL_LONG_DOT);
    lv_obj_align(user_text_label_, LV_ALIGN_LEFT_MID, 0, 0);

    // --- Assistant bubble -------------------------------------------------
    assistant_bubble_ = CreateLayer(main_view_);
    lv_obj_set_pos(assistant_bubble_, kBubbleX, kAssistantBubbleY);
    lv_obj_set_size(assistant_bubble_, kBubbleWidth, kAssistantBubbleHeight);
    StylePanel(assistant_bubble_, kPanel, 10, LV_OPA_90);
    lv_obj_set_style_border_width(assistant_bubble_, 1, 0);
    lv_obj_set_style_border_color(assistant_bubble_, Color(kPanelStroke), 0);
    lv_obj_set_style_pad_all(assistant_bubble_, 6, 0);

    assistant_text_label_ = CreateLabel(assistant_bubble_, kTextPrimary);
    lv_obj_set_width(assistant_text_label_, kBubbleWidth - 12);
    // 3 lines at line_height 20 fit in the 54 px inner height without clipping.
    lv_obj_set_height(assistant_text_label_, kAssistantBubbleHeight - 12);
    lv_label_set_long_mode(assistant_text_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(assistant_text_label_, 1, 0);
    lv_obj_align(assistant_text_label_, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_add_flag(user_bubble_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(assistant_bubble_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildAmbientView() {
    ambient_view_ = CreateLayer(root_);
    lv_obj_set_pos(ambient_view_, 0, kContentY);
    lv_obj_set_size(ambient_view_, width_, kContentHeight);
    lv_obj_set_style_bg_opa(ambient_view_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(ambient_view_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ambient_view_, GeneralClickEvent, LV_EVENT_CLICKED, this);

    // Big clock: a real 48 px font, not a 16 px font scaled by transform_scale.
    // Scaling in LVGL is anchored at the top-left corner, so the old approach
    // shifted the digits right and into the weather card.
    ambient_clock_label_ = CreateLabel(ambient_view_, kTextPrimary);
    lv_obj_set_style_text_font(ambient_clock_label_, &rich_ui_font_clock_48, 0);
    lv_obj_set_pos(ambient_clock_label_, kAmbientClockX, kAmbientClockY);
    lv_obj_set_width(ambient_clock_label_, 168);
    lv_label_set_text(ambient_clock_label_, "--:--");

    ambient_date_label_ = CreateLabel(ambient_view_, kTextSecondary);
    lv_obj_set_style_text_font(ambient_date_label_, &rich_ui_font_16, 0);
    lv_obj_set_pos(ambient_date_label_, kAmbientDateX, kAmbientDateY);
    lv_obj_set_width(ambient_date_label_, 168);
    lv_label_set_text(ambient_date_label_, "--月--日");

    // Mini avatar + speech bubble, per spec §5.5.
    ambient_mini_avatar_ = CreateLayer(ambient_view_);
    lv_obj_set_pos(ambient_mini_avatar_, 18, 122);
    lv_obj_set_size(ambient_mini_avatar_, 72, 54);
    lv_obj_set_style_bg_opa(ambient_mini_avatar_, LV_OPA_TRANSP, 0);

    lv_obj_t* mini_head = CreateLayer(ambient_mini_avatar_);
    lv_obj_set_size(mini_head, 54, 46);
    lv_obj_align(mini_head, LV_ALIGN_TOP_LEFT, 0, 4);
    StylePanel(mini_head, kPanelRaised, 20);
    lv_obj_set_style_border_width(mini_head, 2, 0);
    lv_obj_set_style_border_color(mini_head, Color(kMint), 0);

    lv_obj_t* mini_mask = CreateLayer(mini_head);
    lv_obj_set_size(mini_mask, 42, 26);
    lv_obj_align(mini_mask, LV_ALIGN_CENTER, 0, 0);
    StylePanel(mini_mask, kAvatarMask, 12);

    // Eyes, brows, cheeks and a curved mouth: the same vocabulary as the main
    // avatar, scaled down, so the idle screen reads as the same character.
    for (int i = 0; i < 2; ++i) {
        lv_obj_t* eye = CreateLayer(mini_mask);
        lv_obj_set_size(eye, 7, 10);
        lv_obj_align(eye, i == 0 ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, i == 0 ? 8 : -8, 0);
        StylePanel(eye, kMint, 3);
        mini_eyes_[i] = eye;
    }

    for (int i = 0; i < 2; ++i) {
        lv_obj_t* brow = CreateLayer(mini_mask);
        lv_obj_set_size(brow, 8, 2);
        lv_obj_align(brow, i == 0 ? LV_ALIGN_TOP_LEFT : LV_ALIGN_TOP_RIGHT, i == 0 ? 7 : -7, 3);
        StylePanel(brow, kMint, 1, LV_OPA_70);
        if (i == 0) {
            mini_left_brow_ = brow;
        } else {
            mini_right_brow_ = brow;
        }
    }

    mini_mouth_ = CreateLayer(mini_head);
    lv_obj_set_size(mini_mouth_, 12, 4);
    lv_obj_align(mini_mouth_, LV_ALIGN_BOTTOM_MID, 0, -4);
    StylePanel(mini_mouth_, kMint, 2);

    if (avatar_cfg::kBlush) {
        for (int i = 0; i < 2; ++i) {
            lv_obj_t* blush = CreateLayer(mini_head);
            lv_obj_set_size(blush, 6, 4);
            lv_obj_align(blush, i == 0 ? LV_ALIGN_BOTTOM_LEFT : LV_ALIGN_BOTTOM_RIGHT,
                         i == 0 ? 8 : -8, -11);
            StylePanel(blush, kAvatarBlush, 2, LV_OPA_50);
            lv_obj_add_flag(blush, LV_OBJ_FLAG_HIDDEN);
            if (i == 0) {
                mini_left_blush_ = blush;
            } else {
                mini_right_blush_ = blush;
            }
        }
    }

    ambient_avatar_bubble_ = CreateLayer(ambient_view_);
    lv_obj_set_pos(ambient_avatar_bubble_, 100, 132);
    lv_obj_set_size(ambient_avatar_bubble_, 76, 26);
    StylePanel(ambient_avatar_bubble_, kPanel, 12, LV_OPA_90);
    lv_obj_set_style_border_width(ambient_avatar_bubble_, 1, 0);
    lv_obj_set_style_border_color(ambient_avatar_bubble_, Color(kPanelStroke), 0);

    lv_obj_t* bubble_text = CreateLabel(ambient_avatar_bubble_, kTextSecondary);
    lv_obj_set_style_text_font(bubble_text, &rich_ui_font_12, 0);
    lv_label_set_text(bubble_text, "我在这儿");
    lv_obj_center(bubble_text);

    // --- Weather card, 112x184 per spec ----------------------------------
    ambient_weather_card_ = CreateLayer(ambient_view_);
    lv_obj_set_pos(ambient_weather_card_, kAmbientCardX, kAmbientCardY);
    lv_obj_set_size(ambient_weather_card_, kAmbientCardWidth, kAmbientCardHeight);
    StylePanel(ambient_weather_card_, kPanel, 20, LV_OPA_90);
    lv_obj_set_style_border_width(ambient_weather_card_, 1, 0);
    lv_obj_set_style_border_color(ambient_weather_card_, Color(kPanelStroke), 0);
    lv_obj_add_flag(ambient_weather_card_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ambient_weather_card_, WeatherCardClickEvent, LV_EVENT_CLICKED, this);

    ambient_weather_icon_ = std::make_unique<WeatherIconWidget>();
    ambient_weather_icon_->Create(ambient_weather_card_, 56);
    lv_obj_align(ambient_weather_icon_->root(), LV_ALIGN_TOP_MID, 0, 10);

    ambient_weather_label_ = CreateLabel(ambient_weather_card_, kTextPrimary);
    lv_obj_set_style_text_font(ambient_weather_label_, &rich_ui_font_clock_28, 0);
    lv_obj_set_width(ambient_weather_label_, kAmbientCardWidth);
    lv_obj_set_pos(ambient_weather_label_, 0, 70);
    lv_obj_set_style_text_align(ambient_weather_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_weather_label_, "--°");

    ambient_condition_label_ = CreateLabel(ambient_weather_card_, kTextSecondary);
    lv_obj_set_width(ambient_condition_label_, kAmbientCardWidth);
    lv_obj_set_pos(ambient_condition_label_, 0, 104);
    lv_obj_set_style_text_align(ambient_condition_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_condition_label_, "天气 --");

    // High / low / humidity are three independent rows, as specified.
    ambient_high_label_ = CreateLabel(ambient_weather_card_, kTextSecondary);
    lv_obj_set_style_text_font(ambient_high_label_, &rich_ui_font_12, 0);
    lv_obj_set_width(ambient_high_label_, kAmbientCardWidth);
    lv_obj_set_pos(ambient_high_label_, 0, 132);
    lv_obj_set_style_text_align(ambient_high_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_high_label_, "最高 --°");

    ambient_low_label_ = CreateLabel(ambient_weather_card_, kTextSecondary);
    lv_obj_set_style_text_font(ambient_low_label_, &rich_ui_font_12, 0);
    lv_obj_set_width(ambient_low_label_, kAmbientCardWidth);
    lv_obj_set_pos(ambient_low_label_, 0, 150);
    lv_obj_set_style_text_align(ambient_low_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_low_label_, "最低 --°");

    ambient_humidity_label_ = CreateLabel(ambient_weather_card_, kTextTertiary);
    lv_obj_set_style_text_font(ambient_humidity_label_, &rich_ui_font_12, 0);
    lv_obj_set_width(ambient_humidity_label_, kAmbientCardWidth);
    lv_obj_set_pos(ambient_humidity_label_, 0, 168);
    lv_obj_set_style_text_align(ambient_humidity_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_humidity_label_, "湿度 --%");

    // City label lives in the status bar (per spec, it replaces the brand), so
    // this hidden label only exists to keep the config value reachable.
    ambient_city_label_ = CreateLabel(ambient_view_, kTextSecondary);
    lv_obj_add_flag(ambient_city_label_, LV_OBJ_FLAG_HIDDEN);

    // Bottom hint, Chinese, fades out after 10 s.
    ambient_hint_label_ = CreateLabel(ambient_view_, kTextTertiary);
    lv_obj_set_style_text_font(ambient_hint_label_, &rich_ui_font_12, 0);
    lv_obj_set_size(ambient_hint_label_, width_, LV_SIZE_CONTENT);
    lv_obj_set_pos(ambient_hint_label_, 0, kContentHeight - 18);
    lv_obj_set_style_text_align(ambient_hint_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_hint_label_, "轻触屏幕 或 说「你好小智」");

    BuildWeatherParticles();
    lv_obj_add_flag(ambient_view_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildSystemView() {
    system_view_ = CreateLayer(root_);
    lv_obj_set_pos(system_view_, 0, kContentY);
    lv_obj_set_size(system_view_, width_, kContentHeight);
    lv_obj_set_style_bg_opa(system_view_, LV_OPA_TRANSP, 0);

    lv_obj_t* card = CreateLayer(system_view_);
    lv_obj_set_pos(card, 18, 16);
    lv_obj_set_size(card, 284, 176);
    StylePanel(card, kPanel, 18, LV_OPA_90);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, Color(kPanelStroke), 0);
    lv_obj_set_style_pad_all(card, 16, 0);

    system_icon_label_ = CreateLabel(card, kMint);
    lv_obj_set_style_text_font(system_icon_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(system_icon_label_, LV_ALIGN_TOP_MID, 0, 0);
    lv_label_set_text(system_icon_label_, MATERIAL_SYMBOLS_ROBOT_2);

    system_title_label_ = CreateLabel(card, kTextPrimary);
    lv_obj_set_width(system_title_label_, 250);
    lv_obj_align(system_title_label_, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_text_align(system_title_label_, LV_TEXT_ALIGN_CENTER, 0);

    system_message_label_ = CreateLabel(card, kTextSecondary);
    lv_obj_set_width(system_message_label_, 250);
    lv_obj_align(system_message_label_, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_text_align(system_message_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(system_message_label_, LV_LABEL_LONG_WRAP);

    system_code_label_ = CreateLabel(card, kMint);
    lv_obj_set_style_text_font(system_code_label_, &rich_ui_font_clock_28, 0);
    lv_obj_set_width(system_code_label_, 250);
    lv_obj_align(system_code_label_, LV_ALIGN_TOP_MID, 0, 92);
    lv_obj_set_style_text_align(system_code_label_, LV_TEXT_ALIGN_CENTER, 0);

    system_progress_ = lv_bar_create(card);
    lv_obj_set_size(system_progress_, 240, 9);
    lv_obj_align(system_progress_, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_bar_set_range(system_progress_, 0, 100);
    lv_bar_set_value(system_progress_, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(system_progress_, Color(kPanelRaised), 0);
    lv_obj_set_style_bg_opa(system_progress_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(system_progress_, Color(kMint), LV_PART_INDICATOR);
    lv_obj_set_style_radius(system_progress_, 5, 0);
    lv_obj_set_style_radius(system_progress_, 5, LV_PART_INDICATOR);

    system_progress_label_ = CreateLabel(card, kTextSecondary);
    lv_obj_set_width(system_progress_label_, 250);
    lv_obj_align(system_progress_label_, LV_ALIGN_BOTTOM_MID, 0, -34);
    lv_obj_set_style_text_align(system_progress_label_, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_add_flag(system_progress_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(system_progress_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(system_view_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildToast() {
    toast_ = CreateLayer(root_);
    lv_obj_set_size(toast_, 292, 44);
    lv_obj_align(toast_, LV_ALIGN_TOP_MID, 0, kStatusBarHeight + 4);
    lv_obj_set_style_bg_opa(toast_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(toast_, LV_OBJ_FLAG_CLICKABLE);
}

void RichUiDisplay::BuildLowBatteryPopup() {
    low_battery_popup_ = CreateLayer(root_);
    lv_obj_set_size(low_battery_popup_, 208, 66);
    lv_obj_align(low_battery_popup_, LV_ALIGN_CENTER, 0, 0);
    StylePanel(low_battery_popup_, kCoral, 16);
    lv_obj_set_style_border_width(low_battery_popup_, 1, 0);
    lv_obj_set_style_border_color(low_battery_popup_, Color(kAmber), 0);

    low_battery_label_ = CreateLabel(low_battery_popup_, kTextPrimary);
    lv_obj_set_width(low_battery_label_, 184);
    lv_obj_set_style_text_align(low_battery_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(low_battery_label_, LV_LABEL_LONG_WRAP);
    lv_label_set_text(low_battery_label_, Lang::Strings::BATTERY_NEED_CHARGE);
    lv_obj_center(low_battery_label_);
    lv_obj_add_flag(low_battery_popup_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildQuickPanel() {
    quick_panel_ = std::make_unique<QuickPanel>();
    quick_panel_->Create(root_, width_, height_);

    // The status bar is the swipe target, exactly like a phone OS: the gesture
    // starts on the bar, not in the middle of the screen, so normal taps in the
    // content area keep working.
    quick_panel_->AttachGestureTarget(status_bar_);

    quick_panel_->SetBrightnessCallback([this](int percent) { ApplyBrightness(percent); });
    quick_panel_->SetVolumeCallback([this](int percent) { ApplyVolume(percent); });
    quick_panel_->SetMuteCallback([this](bool muted) { ApplyMute(muted); });
    quick_panel_->SetNightModeCallback([this](bool on) {
        // Night mode is a temporary dim, not a brightness setting: capture the
        // current level when entering and restore exactly that level when
        // leaving. The previous version called ReadBrightness() on the way out,
        // which returned the already-dimmed value, so turning night mode off
        // left the screen stuck at 20%.
        auto* backlight = Board::GetInstance().GetBacklight();
        night_mode_ = on;
        if (on) {
            if (backlight != nullptr) {
                const int current = backlight->brightness();
                if (current > 20) {
                    brightness_before_night_ = current;
                }
            }
            if (brightness_before_night_ <= 0) {
                brightness_before_night_ = 75;
            }
            ESP_LOGI(TAG, "Night mode on: saving brightness %d", brightness_before_night_);
            ApplyBrightness(20);
        } else {
            const int restore = brightness_before_night_ > 0 ? brightness_before_night_ : 75;
            ESP_LOGI(TAG, "Night mode off: restoring brightness %d", restore);
            ApplyBrightness(restore);
        }
    });
    quick_panel_->SetRefreshCallback([]() {
        const int64_t now = esp_timer_get_time();
        auto& standby = StandbyService::GetInstance();
        (void)now;
        standby.RefreshWeatherNow();
    });

    quick_panel_->SetBrightness(ReadBrightness());
    quick_panel_->SetVolume(ReadVolume());
    quick_panel_->SetMuted(ReadVolume() == 0);
}

void RichUiDisplay::ApplyFonts() {
    const lv_font_t* text_font = &BUILTIN_TEXT_FONT;
    if (current_theme_ != nullptr) {
        auto theme_font = current_theme_->GetTextFont();
        if (theme_font != nullptr && theme_font->font() != nullptr) {
            text_font = theme_font->font();
        }
    }

    // Repository-owned static labels use the checked-in 16 px subset. Any text
    // that can come from the server, Wi-Fi SSID, or user configuration keeps the
    // runtime theme font so it can receive dynamic CJK glyphs.
    const std::vector<lv_obj_t*> dynamic_labels = {
        status_label_,       notification_label_,   user_text_label_,   assistant_text_label_,
        system_message_label_, system_code_label_, system_progress_label_, bar_left_label_,
    };
    for (lv_obj_t* label : dynamic_labels) {
        if (label != nullptr) {
            lv_obj_set_style_text_font(label, text_font, 0);
        }
    }

    if (network_label_ != nullptr) {
        lv_obj_set_style_text_font(network_label_, &BUILTIN_ICON_FONT, 0);
    }
    if (mute_label_ != nullptr) {
        lv_obj_set_style_text_font(mute_label_, &BUILTIN_ICON_FONT, 0);
    }
    if (battery_label_ != nullptr) {
        lv_obj_set_style_text_font(battery_label_, &BUILTIN_ICON_FONT, 0);
    }
    if (system_icon_label_ != nullptr) {
        lv_obj_set_style_text_font(system_icon_label_, &BUILTIN_ICON_FONT, 0);
    }
}

void RichUiDisplay::SetSceneTitle(const char* title, const char* detail, const char* hint) {
    if (main_title_label_ != nullptr) {
        lv_label_set_text(main_title_label_, title != nullptr ? title : "");
    }
    if (main_detail_label_ != nullptr) {
        lv_label_set_text(main_detail_label_, detail != nullptr ? detail : "");
    }
    if (main_hint_label_ != nullptr) {
        lv_label_set_text(main_hint_label_, hint != nullptr ? hint : "");
    }
}

bool RichUiDisplay::IsCompactScene() const {
    return scene_ == UiScene::kStandbyActive || scene_ == UiScene::kStandbyAmbient ||
           scene_ == UiScene::kConnecting || scene_ == UiScene::kListening ||
           scene_ == UiScene::kThinking || scene_ == UiScene::kSpeaking ||
           scene_ == UiScene::kNotifying;
}

void RichUiDisplay::FadeInScene(lv_obj_t* view) {
    if (view == nullptr) {
        return;
    }
    // A 180 ms fade replaces the previous hard cut. Only opacity animates, so no
    // layout work happens per frame.
    //
    // Two robustness details that took a real bug to find: starting a second
    // animation on the same object while the first was still running left the
    // view stuck at low opacity (a rapid idle -> connecting -> listening switch
    // produced a blank screen below the status bar). So delete any in-flight
    // animation on this object first, and set the final value immediately after
    // starting -- if the animation is dropped for any reason the view is still
    // visible.
    lv_anim_delete(view, nullptr);
    lv_obj_set_style_opa(view, LV_OPA_TRANSP, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, view);
    lv_anim_set_values(&anim, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&anim, 180);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, [](void* obj, int32_t value) {
        lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), 0);
    });
    lv_anim_set_completed_cb(&anim, [](lv_anim_t* a) {
        if (a->var != nullptr) {
            lv_obj_set_style_opa(static_cast<lv_obj_t*>(a->var), LV_OPA_COVER, 0);
        }
    });
    lv_anim_start(&anim);
}

void RichUiDisplay::ApplyScene() {
    if (root_ == nullptr) {
        return;
    }

    lv_obj_t* active_view = main_view_;
    switch (scene_) {
        case UiScene::kBoot:
        case UiScene::kNetwork:
        case UiScene::kActivating:
        case UiScene::kUpgrading:
        case UiScene::kError:
        case UiScene::kAudioTesting:
            active_view = system_view_;
            break;
        case UiScene::kStandbyAmbient:
            active_view = ambient_view_;
            break;
        default:
            active_view = main_view_;
            break;
    }

    if (main_view_ != nullptr) {
        lv_obj_add_flag(main_view_, LV_OBJ_FLAG_HIDDEN);
    }
    if (ambient_view_ != nullptr) {
        lv_obj_add_flag(ambient_view_, LV_OBJ_FLAG_HIDDEN);
    }
    if (system_view_ != nullptr) {
        lv_obj_add_flag(system_view_, LV_OBJ_FLAG_HIDDEN);
    }
    if (active_view != nullptr) {
        lv_obj_remove_flag(active_view, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(active_view, LV_OPA_COVER, 0);
        lv_obj_move_foreground(active_view);
        FadeInScene(active_view);
    }

    // The status bar and overlay must stay above whichever scene is active.
    // Raising the scene above the quick panel is exactly the bug that made the
    // panel invisible while it still reported open: a scene change (for example
    // a voice interaction starting) moved the scene to the front and buried it.
    if (status_bar_ != nullptr) {
        lv_obj_move_foreground(status_bar_);
    }
    if (toast_ != nullptr) {
        lv_obj_move_foreground(toast_);
    }
    if (low_battery_popup_ != nullptr) {
        lv_obj_move_foreground(low_battery_popup_);
    }
    if (quick_panel_ != nullptr) {
        // A conversation starting is the user's real intent, so the control
        // centre closes rather than hiding the answer. But two things must not
        // close it: a swipe that just opened it (the release can start a chat),
        // and any scene switch that is not a conversation (for example leaving
        // ambient mode). Those used to close the panel the instant it appeared.
        const bool conversation_scene =
            scene_ == UiScene::kListening || scene_ == UiScene::kThinking ||
            scene_ == UiScene::kSpeaking || scene_ == UiScene::kConnecting;
        if (quick_panel_->IsOpen()) {
            if (conversation_scene && !quick_panel_->JustOpened()) {
                ESP_LOGW(TAG, "Scene %d started; closing quick panel", static_cast<int>(scene_));
                quick_panel_->Close();
            } else {
                quick_panel_->RaiseAbove();
            }
        }
    }

    if (avatar_ != nullptr) {
        const bool main_scene = scene_ != UiScene::kStandbyAmbient && scene_ != UiScene::kBoot &&
                                scene_ != UiScene::kNetwork && scene_ != UiScene::kActivating &&
                                scene_ != UiScene::kUpgrading && scene_ != UiScene::kError &&
                                scene_ != UiScene::kAudioTesting;
        avatar_->SetEnabled(main_scene);
        avatar_->SetListening(scene_ == UiScene::kListening);
        avatar_->SetThinking(scene_ == UiScene::kThinking);
        avatar_->SetSpeaking(speaking_active_ && scene_ == UiScene::kSpeaking);
    }

    switch (scene_) {
        case UiScene::kStandbyActive:
            SetSceneTitle("嗨，我在", "说「你好小智」就能唤醒我", "点我 或 按 BOOT 开始");
            break;
        case UiScene::kConnecting:
            SetSceneTitle(Lang::Strings::CONNECTING, "正在连接语音服务", "");
            break;
        case UiScene::kListening:
            SetSceneTitle("我在听…", "请讲，我在记录", "");
            break;
        case UiScene::kThinking:
            SetSceneTitle("让我想想…", "正在组织回答", "");
            break;
        case UiScene::kSpeaking:
            SetSceneTitle("小智", "", "");
            break;
        case UiScene::kNotifying:
            SetSceneTitle("通知", "", "");
            break;
        default:
            break;
    }

    // User and assistant bubbles are independent: the user line is shown while
    // the user is still on screen (listening/thinking/speaking), the assistant
    // line appears once a sentence arrives.
    UpdateBubbleVisibility();

    // When entering ambient mode, schedule the hint to fade out after 10 s.
    if (scene_ == UiScene::kStandbyAmbient) {
        ambient_hint_deadline_us_ = esp_timer_get_time() + kAmbientHintLifetimeUs;
        ambient_hint_visible_ = true;
        if (ambient_hint_label_ != nullptr) {
            lv_obj_remove_flag(ambient_hint_label_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_opa(ambient_hint_label_, LV_OPA_COVER, 0);
        }
    } else {
        ambient_hint_deadline_us_ = 0;
        ambient_hint_visible_ = false;
    }

    UpdateSubtitleLabels();
    UpdateAmbientLabels();
    UpdateSystemLabels();
    TickEffects();
}

void RichUiDisplay::SetScene(UiScene scene) {
    DisplayLockGuard lock(this);
    if (scene_ == scene) {
        return;
    }
    scene_ = scene;
    ApplyScene();
}

void RichUiDisplay::SetTimeInfo(const UiTimeInfo& info) {
    DisplayLockGuard lock(this);
    time_ = info;
    UpdateAmbientLabels();
    UpdateStatusBarLabels();
}

void RichUiDisplay::SetWeatherInfo(const UiWeatherInfo& info) {
    DisplayLockGuard lock(this);
    weather_ = info;
    UpdateAmbientLabels();
}

void RichUiDisplay::SetActivationInfo(const UiActivationInfo& info) {
    DisplayLockGuard lock(this);
    activation_ = info;
    UpdateSystemLabels();
}

void RichUiDisplay::SetUpgradeProgress(int percent, size_t bytes_per_sec) {
    DisplayLockGuard lock(this);
    upgrade_percent_ = std::clamp(percent, 0, 100);
    upgrade_speed_ = bytes_per_sec;
    UpdateSystemLabels();
}

void RichUiDisplay::SetNetworkInfo(const std::string& ssid, bool connected) {
    DisplayLockGuard lock(this);
    network_ssid_ = ssid;
    network_connected_ = connected;
    if (quick_panel_ != nullptr) {
        quick_panel_->SetWifiState(connected, ssid);
    }
    UpdateSystemLabels();
    UpdateStatusBarLabels();
}

void RichUiDisplay::SetSpeakingActive(bool active) {
    DisplayLockGuard lock(this);
    speaking_active_ = active;
    if (avatar_ != nullptr) {
        avatar_->SetSpeaking(active);
    }
}

void RichUiDisplay::AttachTouch(esp_lcd_touch_handle_t touch) {
    if (touch == nullptr || display_ == nullptr) {
        return;
    }
    touch_ = touch;
    const lvgl_port_touch_cfg_t touch_config = {
        .disp = display_,
        .handle = touch,
        .scale = {.x = 1.0f, .y = 1.0f},
    };
    touch_indev_ = lvgl_port_add_touch(&touch_config);
    if (touch_indev_ == nullptr) {
        ESP_LOGE(TAG, "Failed to register LVGL touch input");
    } else {
        ESP_LOGI(TAG, "LVGL touch input registered");
    }
}

// --- Hardware bridges ------------------------------------------------------

int RichUiDisplay::ReadBrightness() const {
    auto* backlight = Board::GetInstance().GetBacklight();
    return backlight != nullptr ? backlight->brightness() : 75;
}

int RichUiDisplay::ReadVolume() const {
    auto* codec = Board::GetInstance().GetAudioCodec();
    return codec != nullptr ? codec->output_volume() : 70;
}

void RichUiDisplay::ApplyBrightness(int percent) {
    auto* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr) {
        return;
    }
    const int clamped = std::clamp(percent, 5, 100);
    if (clamped == last_brightness_) {
        return;
    }
    last_brightness_ = clamped;
    // permanent = true so the choice survives a reboot. Night mode's temporary
    // dim is deliberately NOT persisted: it passes permanent=false so a reboot
    // does not come back dark.
    backlight->SetBrightness(static_cast<uint8_t>(clamped), !night_mode_);
    // Keep the slider showing the real level, including while dimmed, so the
    // user can see what night mode did.
    if (quick_panel_ != nullptr) {
        quick_panel_->SetBrightness(clamped);
    }
}

void RichUiDisplay::ApplyVolume(int percent) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec == nullptr) {
        return;
    }
    const int clamped = std::clamp(percent, 0, 100);
    if (clamped != last_volume_) {
        last_volume_ = clamped;
        codec->SetOutputVolume(clamped);
    }
    // Push the level into the UI even when the hardware value did not change:
    // the slider and the mute toggle are two views of one value and both must
    // agree after a mute/unmute round trip.
    const bool muted = clamped == 0;
    last_muted_ = muted;
    if (quick_panel_ != nullptr) {
        quick_panel_->SetVolume(clamped);
    }
    if (bar_volume_label_ != nullptr) {
        lv_label_set_text(bar_volume_label_,
                          muted ? MATERIAL_SYMBOLS_VOLUME_OFF : MATERIAL_SYMBOLS_VOLUME_UP);
    }
}

void RichUiDisplay::ApplyMute(bool muted) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec == nullptr) {
        return;
    }
    // Muting stores the previous level so unmuting restores it instead of
    // jumping to an arbitrary default. The saved value lives on the object, not
    // in a function-static: a static survived across instances and a stale value
    // from an earlier boot made "unmute" restore the wrong level.
    if (muted) {
        const int current = codec->output_volume();
        if (current > 0) {
            saved_volume_ = current;
        }
        ESP_LOGI(TAG, "Mute: saving volume %d", saved_volume_);
        ApplyVolume(0);
    } else {
        const int restore = saved_volume_ > 0 ? saved_volume_ : 70;
        ESP_LOGI(TAG, "Unmute: restoring volume %d", restore);
        ApplyVolume(restore);
    }
}

// --- Event handlers --------------------------------------------------------

void RichUiDisplay::GeneralClickEvent(lv_event_t* event) {
    auto* display = static_cast<RichUiDisplay*>(lv_event_get_user_data(event));
    if (display == nullptr) {
        return;
    }
    // A tap that ended a quick-panel drag must not also start a conversation.
    // This guard is what stops "swipe down to open the panel" from simultaneously
    // starting a chat, which previously made the panel flash and disappear.
    //
    // The same guard must cover the ambient-mode tap: in ambient mode a tap calls
    // ExitAmbient(), which switches scene, and the scene switch closed the panel
    // that the same swipe had just opened.
    if (display->quick_panel_ != nullptr) {
        if (display->quick_panel_->IsOpen() || display->quick_panel_->ConsumeSwipeTapGuard()) {
            return;
        }
    }
    const bool ambient = display->scene_ == UiScene::kStandbyAmbient;
    Application::GetInstance().Schedule([ambient]() {
        if (ambient) {
            StandbyService::GetInstance().ExitAmbient();
        } else {
            Application::GetInstance().ToggleChatState();
        }
    });
}

void RichUiDisplay::AvatarClickEvent(lv_event_t* event) {
    auto* display = static_cast<RichUiDisplay*>(lv_event_get_user_data(event));
    if (display == nullptr) {
        return;
    }
    lv_event_stop_bubbling(event);
    if (display->quick_panel_ != nullptr && display->quick_panel_->IsOpen()) {
        return;
    }
    // This callback runs inside the LVGL task, so the display is already locked
    // by the caller's event dispatch. Do not take a DisplayLockGuard here: it
    // would recurse into the same mutex and the scene ended up blank because the
    // redraw never completed.
    if (display->avatar_ != nullptr) {
        display->avatar_->PlayTouchFeedback();
    }
    const bool ambient = display->scene_ == UiScene::kStandbyAmbient;
    Application::GetInstance().Schedule([ambient]() {
        if (ambient) {
            StandbyService::GetInstance().ExitAmbient();
        } else {
            Application::GetInstance().ToggleChatState();
        }
    });
}

void RichUiDisplay::WeatherCardClickEvent(lv_event_t* event) {
    lv_event_stop_bubbling(event);
    auto* display = static_cast<RichUiDisplay*>(lv_event_get_user_data(event));
    if (display == nullptr) {
        return;
    }
    if (display->quick_panel_ != nullptr && display->quick_panel_->IsOpen()) {
        return;
    }

    // 30 s cooldown: without it, repeated taps each fired an Open-Meteo request.
    const int64_t now = esp_timer_get_time();
    if (display->last_weather_refresh_us_ != 0 &&
        now - display->last_weather_refresh_us_ < kWeatherCooldownUs) {
        const int remaining =
            static_cast<int>((kWeatherCooldownUs - (now - display->last_weather_refresh_us_)) /
                             1000000) +
            1;
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "天气刚更新，%d 秒后可再试", remaining);
        display->ShowNotification(buffer, 2000);
        return;
    }
    display->last_weather_refresh_us_ = now;

    // Refresh keeps ambient mode and restarts its idle timer, per spec §5.5.
    Application::GetInstance().Schedule([]() {
        auto& standby = StandbyService::GetInstance();
        standby.RefreshWeatherNow();
        standby.ExitAmbient();
    });
}

void RichUiDisplay::UiTimerCallback(lv_timer_t* timer) {
    auto* display = static_cast<RichUiDisplay*>(lv_timer_get_user_data(timer));
    if (display != nullptr) {
        display->TickEffects();
    }
}

void RichUiDisplay::TickAvatar() {
    if (avatar_ != nullptr) {
        avatar_->Tick();
    }
}

void RichUiDisplay::FadeOutHint() {
    if (ambient_hint_label_ == nullptr || !ambient_hint_visible_) {
        return;
    }
    ambient_hint_visible_ = false;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ambient_hint_label_);
    lv_anim_set_values(&anim, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&anim, kAmbientHintFadeMs);
    lv_anim_set_exec_cb(&anim, [](void* obj, int32_t value) {
        lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), 0);
    });
    lv_anim_set_completed_cb(&anim, [](lv_anim_t* a) {
        auto* label = static_cast<lv_obj_t*>(a->var);
        if (label != nullptr) {
            lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
        }
    });
    lv_anim_start(&anim);
}

void RichUiDisplay::TickEffects() {
    animation_phase_ = (animation_phase_ + 1) % 20;
    const bool listening = scene_ == UiScene::kListening;
    const bool thinking = scene_ == UiScene::kThinking;
    const bool speaking = scene_ == UiScene::kSpeaking && speaking_active_;

    TickAvatar();

    // The ambient mini robot only animates while ambient mode is visible.
    if (scene_ == UiScene::kStandbyAmbient) {
        TickMiniAvatar(animation_phase_ + static_cast<int>(esp_timer_get_time() / 100000));
    }

    const int64_t now = esp_timer_get_time();

    if (notification_deadline_us_ != 0 && now >= notification_deadline_us_) {
        notification_deadline_us_ = 0;
        if (notification_label_ != nullptr) {
            lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // Ambient hint: fade out 10 s after entering the scene.
    if (ambient_hint_deadline_us_ != 0 && now >= ambient_hint_deadline_us_) {
        ambient_hint_deadline_us_ = 0;
        FadeOutHint();
    }

    if (pulse_ring_ != nullptr) {
        if (listening || speaking) {
            lv_obj_remove_flag(pulse_ring_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_border_color(pulse_ring_, Color(speaking ? kMint : kIndigo), 0);
            const lv_opa_t opacity = (animation_phase_ % 10 < 5) ? LV_OPA_50 : LV_OPA_10;
            lv_obj_set_style_border_opa(pulse_ring_, opacity, 0);
        } else {
            lv_obj_add_flag(pulse_ring_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (int i = 0; i < static_cast<int>(wave_bars_.size()); ++i) {
        lv_obj_t* bar = wave_bars_[i];
        if (bar == nullptr) {
            continue;
        }
        if (listening || speaking) {
            lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
            const int level = (animation_phase_ + i * 4) % 8;
            const int height = 8 + level * 4;
            lv_obj_set_height(bar, height);
            lv_obj_set_y(bar, 84 - height);
        } else {
            lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (int i = 0; i < static_cast<int>(thinking_dots_.size()); ++i) {
        lv_obj_t* dot = thinking_dots_[i];
        if (dot == nullptr) {
            continue;
        }
        if (thinking) {
            lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
            const bool active = (animation_phase_ / 3) % 3 == i;
            lv_obj_set_style_bg_opa(dot, active ? LV_OPA_COVER : LV_OPA_30, 0);
        } else {
            lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
        }
    }

#if CONFIG_RICH_UI_RAIN_SNOW_FX
    const bool particles =
        scene_ == UiScene::kStandbyAmbient && weather_.valid &&
        (weather_.kind == UiWeatherKind::kRain || weather_.kind == UiWeatherKind::kDrizzle ||
         weather_.kind == UiWeatherKind::kThunder || weather_.kind == UiWeatherKind::kSnow);
    const bool snow = weather_.kind == UiWeatherKind::kSnow;
    for (int i = 0; i < static_cast<int>(weather_particles_.size()); ++i) {
        lv_obj_t* particle = weather_particles_[i];
        if (particle == nullptr) {
            continue;
        }
        if (!particles) {
            lv_obj_add_flag(particle, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(particle, LV_OBJ_FLAG_HIDDEN);
        const int y = (15 + animation_phase_ * (snow ? 3 : 7) + i * 19) % 190;
        const int x = 8 + (i * 31) % 168;
        lv_obj_set_pos(particle, x, y);
        lv_obj_set_size(particle, snow ? 4 : 2, snow ? 4 : 8);
        lv_obj_set_style_bg_color(particle, Color(snow ? kTextPrimary : kIndigo), 0);
    }
#endif
}

void RichUiDisplay::UpdateBubbleVisibility() {
    // Shows or hides the two chat bubbles without touching the rest of the view.
    //
    // This exists because SetChatMessage() used to call ApplyScene(), which
    // replays the whole scene transition including a 180 ms fade that starts at
    // opacity 0. Every incoming sentence therefore blanked and re-faded the
    // screen, which the eye reads as flicker at low frame rate. Bubble
    // visibility does not need a scene transition at all.
    const bool conversation = !subtitle_hidden_ && (scene_ == UiScene::kListening ||
                                                    scene_ == UiScene::kThinking ||
                                                    scene_ == UiScene::kSpeaking);
    if (user_bubble_ != nullptr) {
        const bool show = conversation && !user_text_.empty();
        if (show) {
            lv_obj_remove_flag(user_bubble_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(user_bubble_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (assistant_bubble_ != nullptr) {
        const bool show = conversation && !assistant_text_.empty();
        if (show) {
            lv_obj_remove_flag(assistant_bubble_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(assistant_bubble_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void RichUiDisplay::ApplyMiniMood(int mood) {
    if (mini_eyes_[0] == nullptr || mini_mouth_ == nullptr) {
        return;
    }
    // A small, fixed set of expressions. Cycling through them every few seconds
    // is what keeps the idle screen from looking like a frozen picture.
    int eye_h = 10;
    int eye_w = 7;
    int mouth_w = 12;
    int mouth_h = 4;
    bool blush = false;
    uint32_t color = kMint;

    switch (mood) {
        case 0:  // calm
            break;
        case 1:  // happy: squint + wider mouth + cheeks
            eye_h = 5;
            mouth_w = 14;
            mouth_h = 5;
            blush = true;
            break;
        case 2:  // curious: one eye taller, mouth small
            eye_h = 8;
            mouth_w = 8;
            mouth_h = 5;
            break;
        case 3:  // wink
            eye_h = 10;
            mouth_w = 12;
            mouth_h = 5;
            blush = true;
            break;
        default:
            break;
    }

    for (int i = 0; i < 2; ++i) {
        lv_obj_t* eye = mini_eyes_[i];
        if (eye == nullptr) {
            continue;
        }
        const int h = (mood == 3 && i == 1) ? 2 : eye_h;
        lv_obj_set_size(eye, eye_w, h);
        lv_obj_align(eye, i == 0 ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, i == 0 ? 8 : -8, 0);
        // Curious looks slightly to one side.
        if (mood == 2) {
            lv_obj_set_style_translate_x(eye, i == 0 ? 1 : -1, 0);
        } else {
            lv_obj_set_style_translate_x(eye, 0, 0);
        }
    }

    lv_obj_set_size(mini_mouth_, mouth_w, mouth_h);
    lv_obj_align(mini_mouth_, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_style_bg_color(mini_mouth_, Color(color), 0);
    // Rounder bottom edge reads as a smile at this size.
    lv_obj_set_style_radius(mini_mouth_, mood == 1 ? 3 : 2, 0);

    lv_obj_t* blushes[] = {mini_left_blush_, mini_right_blush_};
    for (lv_obj_t* item : blushes) {
        if (item == nullptr) {
            continue;
        }
        if (blush) {
            lv_obj_remove_flag(item, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(item, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void RichUiDisplay::TickMiniAvatar(int tick) {
    if (mini_eyes_[0] == nullptr) {
        return;
    }
    // Blink: brief closure, then restore whatever mood is current.
    if (mini_blink_end_tick_ >= 0) {
        if (tick >= mini_blink_end_tick_) {
            mini_blink_end_tick_ = -1;
            ApplyMiniMood(mini_mood_);
        }
        return;
    }
    if (tick >= mini_next_blink_tick_) {
        mini_blink_end_tick_ = tick + 2;
        mini_next_blink_tick_ = tick + 25 + static_cast<int>(esp_random() % 30);
        for (lv_obj_t* eye : mini_eyes_) {
            if (eye != nullptr) {
                lv_obj_set_height(eye, 2);
            }
        }
        return;
    }
    // Mood change every ~6-12 s.
    if (tick >= mini_next_mood_tick_) {
        mini_next_mood_tick_ = tick + 60 + static_cast<int>(esp_random() % 60);
        mini_mood_ = static_cast<int>(esp_random() % 4);
        ApplyMiniMood(mini_mood_);
    }
}

void RichUiDisplay::UpdateSubtitleLabels() {
    if (user_text_label_ != nullptr) {
        lv_label_set_text(user_text_label_, user_text_.c_str());
    }
    if (assistant_text_label_ != nullptr) {
        lv_label_set_text(assistant_text_label_, assistant_text_.c_str());
    }
}

void RichUiDisplay::AppendAssistantSentence(const std::string& sentence) {
    if (sentence.empty()) {
        assistant_lines_.clear();
        assistant_text_.clear();
        return;
    }
    if (!assistant_lines_.empty() && assistant_lines_.back() == sentence) {
        return;
    }
    assistant_lines_.push_back(sentence);
    // Keep the last 3 sentences: the bubble holds exactly 3 lines at 16 px.
    while (assistant_lines_.size() > 3) {
        assistant_lines_.pop_front();
    }
    assistant_text_.clear();
    for (const auto& line : assistant_lines_) {
        if (!assistant_text_.empty()) {
            assistant_text_ += "\n";
        }
        assistant_text_ += line;
    }
}

void RichUiDisplay::UpdateAmbientLabels() {
    if (ambient_clock_label_ != nullptr) {
        if (time_.valid) {
            char buffer[8];
            snprintf(buffer, sizeof(buffer), "%02d:%02d", time_.hour, time_.minute);
            lv_label_set_text(ambient_clock_label_, buffer);
        } else {
            lv_label_set_text(ambient_clock_label_, "--:--");
        }
    }

    if (ambient_date_label_ != nullptr) {
        if (time_.valid) {
            char buffer[32];
            snprintf(buffer, sizeof(buffer), "%d月%d日 %s", time_.month, time_.day,
                     WeekdayName(time_.weekday));
            lv_label_set_text(ambient_date_label_, buffer);
        } else {
            lv_label_set_text(ambient_date_label_, "--月--日");
        }
    }

    if (ambient_weather_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[16];
            snprintf(buffer, sizeof(buffer), "%.0f°", weather_.temperature);
            lv_label_set_text(ambient_weather_label_, buffer);
        } else {
            lv_label_set_text(ambient_weather_label_, "--°");
        }
    }

    if (ambient_condition_label_ != nullptr) {
        lv_label_set_text(ambient_condition_label_,
                          weather_.valid ? weather_.condition.c_str() : "天气 --");
    }

    if (ambient_high_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[20];
            snprintf(buffer, sizeof(buffer), "最高 %.0f°", weather_.temperature_max);
            lv_label_set_text(ambient_high_label_, buffer);
        } else {
            lv_label_set_text(ambient_high_label_, "最高 --°");
        }
    }

    if (ambient_low_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[20];
            snprintf(buffer, sizeof(buffer), "最低 %.0f°", weather_.temperature_min);
            lv_label_set_text(ambient_low_label_, buffer);
        } else {
            lv_label_set_text(ambient_low_label_, "最低 --°");
        }
    }

    if (ambient_humidity_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[20];
            snprintf(buffer, sizeof(buffer), "湿度 %d%%", weather_.humidity);
            lv_label_set_text(ambient_humidity_label_, buffer);
        } else {
            lv_label_set_text(ambient_humidity_label_, "湿度 --%");
        }
    }

    if (ambient_city_label_ != nullptr) {
        const char* city =
            weather_.city.empty() ? CONFIG_RICH_UI_WEATHER_CITY : weather_.city.c_str();
        lv_label_set_text(ambient_city_label_, city);
    }

    if (ambient_weather_icon_ != nullptr) {
        ambient_weather_icon_->SetKind(weather_.valid ? weather_.kind : UiWeatherKind::kUnknown,
                                       weather_.is_day);
    }

    UpdateStatusBarLabels();
}

void RichUiDisplay::UpdateSystemLabels() {
    if (system_title_label_ == nullptr || system_message_label_ == nullptr) {
        return;
    }

    const char* title = Lang::Strings::INITIALIZING;
    const char* icon = MATERIAL_SYMBOLS_ROBOT_2;
    switch (scene_) {
        case UiScene::kBoot:
            title = "小智";
            break;
        case UiScene::kNetwork:
            title = network_connected_ ? Lang::Strings::CONNECTION_SUCCESSFUL
                                       : Lang::Strings::CONNECTING;
            icon = MATERIAL_SYMBOLS_WIFI;
            break;
        case UiScene::kActivating:
            title = Lang::Strings::ACTIVATION;
            icon = MATERIAL_SYMBOLS_LINK;
            break;
        case UiScene::kUpgrading:
            title = Lang::Strings::UPGRADING;
            icon = MATERIAL_SYMBOLS_DOWNLOAD;
            break;
        case UiScene::kError:
            title = Lang::Strings::ERROR;
            icon = MATERIAL_SYMBOLS_WARNING;
            break;
        case UiScene::kAudioTesting:
            title = "音频测试";
            break;
        default:
            break;
    }

    if (system_icon_label_ != nullptr) {
        lv_label_set_text(system_icon_label_, icon);
    }
    lv_label_set_text(system_title_label_, title);

    std::string detail = status_text_;
    if (scene_ == UiScene::kNetwork && !network_ssid_.empty()) {
        detail = network_ssid_;
    }
    lv_label_set_text(system_message_label_, detail.c_str());

    if (system_code_label_ != nullptr) {
        lv_label_set_text(system_code_label_, activation_.code.c_str());
        if (activation_.code.empty()) {
            lv_obj_add_flag(system_code_label_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(system_code_label_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    const bool show_progress = scene_ == UiScene::kUpgrading && upgrade_percent_ >= 0;
    if (system_progress_ != nullptr) {
        if (show_progress) {
            lv_bar_set_value(system_progress_, upgrade_percent_, LV_ANIM_OFF);
            lv_obj_remove_flag(system_progress_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(system_progress_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (system_progress_label_ != nullptr) {
        if (show_progress) {
            char buffer[48];
            snprintf(buffer, sizeof(buffer), "%d%%  %u KB/s", upgrade_percent_,
                     static_cast<unsigned>(upgrade_speed_ / 1024));
            lv_label_set_text(system_progress_label_, buffer);
            lv_obj_remove_flag(system_progress_label_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(system_progress_label_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void RichUiDisplay::UpdateStatusBarLabels() {
    // Clock: prefer the synchronized time, fall back to the system clock only
    // when it looks real (year >= 2025), never 1970.
    if (bar_clock_label_ != nullptr) {
        int hour = 0;
        int minute = 0;
        bool valid = false;
        if (time_.valid) {
            hour = time_.hour;
            minute = time_.minute;
            valid = true;
        } else {
            const time_t now = time(nullptr);
            struct tm local = {};
            localtime_r(&now, &local);
            if (local.tm_year + 1900 >= 2025) {
                hour = local.tm_hour;
                minute = local.tm_min;
                valid = true;
            }
        }
        char buffer[8];
        if (valid) {
            snprintf(buffer, sizeof(buffer), "%02d:%02d", hour, minute);
        } else {
            snprintf(buffer, sizeof(buffer), "--:--");
        }
        lv_label_set_text(bar_clock_label_, buffer);
        if (quick_panel_ != nullptr) {
            quick_panel_->SetClockText(buffer);
        }
    }

    // Left label: the city in ambient mode (per spec), the SSID while
    // connecting, otherwise the brand.
    if (bar_left_label_ != nullptr) {
        const char* text = "小智";
        if (scene_ == UiScene::kStandbyAmbient) {
            text = weather_.city.empty() ? CONFIG_RICH_UI_WEATHER_CITY : weather_.city.c_str();
        } else if (!network_connected_ && !network_ssid_.empty()) {
            text = network_ssid_.c_str();
        }
        lv_label_set_text(bar_left_label_, text);
    }
}

void RichUiDisplay::SetStatus(const char* status) {
    DisplayLockGuard lock(this);
    const std::string new_status = status != nullptr ? status : "";
    // Upstream calls SetStatus() very frequently (every state transition and
    // some timers). Re-running the scene transition here caused the same flicker
    // as SetChatMessage(): each call restarted the fade. Only touch the labels.
    const bool changed = new_status != status_text_;
    status_text_ = new_status;
    notification_deadline_us_ = 0;
    if (notification_label_ != nullptr) {
        lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    }
    if (!changed) {
        return;
    }
    if (scene_ == UiScene::kStandbyActive || scene_ == UiScene::kConnecting ||
        scene_ == UiScene::kListening || scene_ == UiScene::kThinking ||
        scene_ == UiScene::kSpeaking || scene_ == UiScene::kNotifying) {
        // Conversation scenes show their own title/detail; only the system
        // message label needs the new text.
        if (system_message_label_ != nullptr) {
            lv_label_set_text(system_message_label_, status_text_.c_str());
        }
    } else {
        UpdateSystemLabels();
    }
}

void RichUiDisplay::ShowNotification(const std::string& notification, int duration_ms) {
    ShowNotification(notification.c_str(), duration_ms);
}

void RichUiDisplay::ShowNotification(const char* notification, int duration_ms) {
    DisplayLockGuard lock(this);
    notification_text_ = notification != nullptr ? notification : "";
    if (notification_label_ == nullptr) {
        return;
    }

    lv_label_set_text(notification_label_, notification_text_.c_str());
    lv_obj_remove_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(notification_label_);

    // Upstream calls ShowNotification(..., 30000) for network/upgrade messages.
    // A 30 s banner would cover the whole UI, so clamp it to a readable window.
    const int clamped = std::clamp(duration_ms, 1000, 8000);
    esp_timer_stop(notification_timer_);
    notification_deadline_us_ = esp_timer_get_time() + static_cast<int64_t>(clamped) * 1000;
}

bool RichUiDisplay::SetEmotion(const char* emotion) {
    DisplayLockGuard lock(this);
    emotion_ = emotion != nullptr ? emotion : "neutral";
    if (avatar_ != nullptr) {
        avatar_->SetMood(emotion_);
    }
    return emotion != nullptr && emotion[0] != '\0';
}

void RichUiDisplay::SetChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    std::string role_name = role != nullptr ? role : "";
    std::string text = content != nullptr ? content : "";
    if (role_name == "user") {
        user_text_ = std::move(text);
    } else if (role_name == "assistant") {
        AppendAssistantSentence(text);
    } else if (role_name == "system" && !text.empty()) {
        status_text_ = std::move(text);
    }
    UpdateSubtitleLabels();
    // Only the bubbles change; do NOT call ApplyScene() here. See
    // UpdateBubbleVisibility() for why replaying the scene transition on every
    // sentence made the screen flicker.
    UpdateBubbleVisibility();
}

void RichUiDisplay::RemoveChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    std::string role_name = role != nullptr ? role : "";
    std::string text = content != nullptr ? content : "";
    if (role_name == "user" && user_text_ == text) {
        user_text_.clear();
    } else if (role_name == "assistant") {
        assistant_lines_.erase(std::remove(assistant_lines_.begin(), assistant_lines_.end(), text),
                               assistant_lines_.end());
        assistant_text_.clear();
        for (const auto& line : assistant_lines_) {
            if (!assistant_text_.empty()) {
                assistant_text_ += "\n";
            }
            assistant_text_ += line;
        }
    }
    UpdateSubtitleLabels();
}

void RichUiDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);
    user_text_.clear();
    assistant_text_.clear();
    assistant_lines_.clear();
    UpdateSubtitleLabels();
}

void RichUiDisplay::UpdateStatusBar(bool update_all) {
    auto& app = Application::GetInstance();
    auto& board = Board::GetInstance();
    auto codec = board.GetAudioCodec();

    if (pm_lock_ != nullptr) {
        esp_pm_lock_acquire(pm_lock_);
    }

    {
        DisplayLockGuard lock(this);

        // --- Volume / mute icon ------------------------------------------
        if (codec != nullptr) {
            const int volume = codec->output_volume();
            const bool muted = volume == 0;
            if (muted != last_muted_ || update_all) {
                last_muted_ = muted;
                if (bar_volume_label_ != nullptr) {
                    lv_label_set_text(bar_volume_label_,
                                      muted ? MATERIAL_SYMBOLS_VOLUME_OFF
                                            : MATERIAL_SYMBOLS_VOLUME_UP);
                }
                if (quick_panel_ != nullptr) {
                    quick_panel_->SetMuted(muted);
                    if (update_all) {
                        quick_panel_->SetVolume(volume);
                    }
                }
            }
            if (update_all && quick_panel_ != nullptr) {
                quick_panel_->SetVolume(volume);
            }
        }

        // --- Brightness into the quick panel ------------------------------
        // Only mirror the hardware value while the user is not interacting with
        // the slider, and never while night mode holds a temporary dim: pushing
        // the dimmed value back would overwrite the level the user set.
        auto* backlight = board.GetBacklight();
        if (backlight != nullptr && !night_mode_ && quick_panel_ != nullptr) {
            const int brightness = backlight->brightness();
            if (update_all && brightness != last_brightness_) {
                last_brightness_ = brightness;
                quick_panel_->SetBrightness(brightness);
            }
        }

        // --- Battery ------------------------------------------------------
        int battery_level = 0;
        bool charging = false;
        bool discharging = false;
        if (board.GetBatteryLevel(battery_level, charging, discharging)) {
            const char* icon = nullptr;
            if (charging) {
                icon = MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_BOLT;
            } else {
                const char* levels[] = {
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_0,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_1,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_2,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_3,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_4,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_5,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_6,
                    MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_FULL,
                };
                const int index =
                    battery_level <= 0
                        ? 0
                        : (battery_level >= 100 ? 7 : 1 + ((battery_level - 1) * 6 / 99));
                icon = levels[index];
            }

            if (battery_label_ != nullptr && battery_icon_ != icon) {
                battery_icon_ = icon;
                lv_label_set_text(battery_label_, icon);
            }
            if (quick_panel_ != nullptr) {
                quick_panel_->SetBatteryState(true, battery_level, charging);
            }
            last_battery_level_ = battery_level;
            last_charging_ = charging;

            if (low_battery_popup_ != nullptr && !update_all) {
                const bool low = discharging && battery_level <= 0;
                if (low && lv_obj_has_flag(low_battery_popup_, LV_OBJ_FLAG_HIDDEN)) {
                    lv_obj_remove_flag(low_battery_popup_, LV_OBJ_FLAG_HIDDEN);
                    app.Schedule([&app]() { app.PlaySound(Lang::Sounds::OGG_LOW_BATTERY); });
                } else if (!low) {
                    lv_obj_add_flag(low_battery_popup_, LV_OBJ_FLAG_HIDDEN);
                }
            }
        } else if (battery_label_ != nullptr && battery_icon_ != nullptr) {
            battery_icon_ = nullptr;
            lv_label_set_text(battery_label_, "");
            if (quick_panel_ != nullptr) {
                quick_panel_->SetBatteryState(false, 0, false);
            }
        }

        // With no battery the icon slot stays empty, so move the volume icon out
        // to the right edge instead of leaving a gap where the battery would be.
        // ESP32-S3-BOX-3 has no fuel gauge, so this is the normal case there.
        if (battery_label_ != nullptr && bar_volume_label_ != nullptr) {
            const bool battery_shown = battery_icon_ != nullptr;
            const int volume_offset = battery_shown ? -50 : -10;
            if (volume_offset != last_volume_offset_) {
                last_volume_offset_ = volume_offset;
                lv_obj_align(bar_volume_label_, LV_ALIGN_RIGHT_MID, volume_offset, 0);
            }
        }

        // --- Network icon -------------------------------------------------
        static int seconds_counter = 0;
        if (update_all || seconds_counter++ % 10 == 0) {
            const DeviceState state = app.GetDeviceState();
            static const std::vector<DeviceState> allowed_states = {
                kDeviceStateIdle,      kDeviceStateStarting,   kDeviceStateWifiConfiguring,
                kDeviceStateListening, kDeviceStateActivating,
            };
            if (std::find(allowed_states.begin(), allowed_states.end(), state) !=
                allowed_states.end()) {
                const char* icon = board.GetNetworkStateIcon();
                if (network_label_ != nullptr && icon != nullptr && network_icon_ != icon) {
                    network_icon_ = icon;
                    lv_label_set_text(network_label_, icon);
                }
            }
        }

        UpdateStatusBarLabels();
    }

    if (pm_lock_ != nullptr) {
        esp_pm_lock_release(pm_lock_);
    }
}

void RichUiDisplay::SetPowerSaveMode(bool on) {
    SetEmotion(on ? "sleepy" : "neutral");
    if (on) {
        SetStatus(Lang::Strings::STANDBY);
    }
}

void RichUiDisplay::SetTheme(Theme* theme) {
    if (theme == nullptr) {
        return;
    }
    Display::SetTheme(theme);
    DisplayLockGuard lock(this);
    ApplyFonts();
}

void RichUiDisplay::SetPreviewImage(std::unique_ptr<LvglImage> image) { (void)image; }

void RichUiDisplay::SetHideSubtitle(bool hide) {
    DisplayLockGuard lock(this);
    subtitle_hidden_ = hide;
    ApplyScene();
}

// --- Synthetic input, used by the local validation endpoints ---------------

void RichUiDisplay::InjectReadCallback(lv_indev_t* indev, lv_indev_data_t* data) {
    auto* display = static_cast<RichUiDisplay*>(lv_indev_get_user_data(indev));
    if (display == nullptr || display->inject_points_.empty()) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    // Emit one sample per read. The LVGL task polls this every few ms, which is
    // what gives the gesture handler a realistic move sequence and velocity.
    if (display->inject_index_ < display->inject_points_.size()) {
        const UiTouchPoint& point = display->inject_points_[display->inject_index_];
        data->point.x = static_cast<lv_coord_t>(point.x);
        data->point.y = static_cast<lv_coord_t>(point.y);
        data->state = LV_INDEV_STATE_PRESSED;
        display->inject_pressed_ = true;
        if (display->inject_index_ + 1 < display->inject_points_.size()) {
            display->inject_index_++;
        } else if (display->inject_hold_ticks_ > 0) {
            // Stay on the last point for the requested hold, then release.
            display->inject_hold_ticks_--;
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
            display->inject_released_ = true;
        }
        return;
    }

    data->state = LV_INDEV_STATE_RELEASED;
    display->inject_released_ = true;
}

bool RichUiDisplay::InjectTouchGesture(const std::vector<UiTouchPoint>& points, int step_delay_ms,
                                       int hold_ms) {
    if (points.empty()) {
        return false;
    }

    // Set up the sequence while holding the lock, then release it before waiting.
    // Holding the lock through the wait deadlocked the gesture: the LVGL task is
    // what calls InjectReadCallback(), so it could never consume a single point
    // and every injected gesture timed out with no press delivered.
    {
        DisplayLockGuard lock(this);
        if (display_ == nullptr) {
            return false;
        }

        if (inject_indev_ == nullptr) {
            inject_indev_ = lv_indev_create();
            if (inject_indev_ == nullptr) {
                ESP_LOGE(TAG, "Failed to create synthetic input device");
                return false;
            }
            lv_indev_set_type(inject_indev_, LV_INDEV_TYPE_POINTER);
            lv_indev_set_display(inject_indev_, display_);
            lv_indev_set_read_cb(inject_indev_, InjectReadCallback);
            lv_indev_set_user_data(inject_indev_, this);
        }

        inject_points_ = points;
        inject_index_ = 0;
        // hold_ms is expressed in polls of the LVGL task; 20 ms is a safe upper
        // bound for the port's read period, so divide rather than multiply.
        inject_hold_ticks_ = std::max(1, hold_ms / 20);
        inject_pressed_ = false;
        inject_released_ = false;
    }

    // Give the LVGL task time to consume the whole sequence before returning, so
    // the caller can capture a frame that already reflects the gesture.
    const int expected_ms = step_delay_ms * static_cast<int>(points.size()) + hold_ms + 400;
    const int64_t deadline = esp_timer_get_time() + static_cast<int64_t>(expected_ms) * 1000;
    while (esp_timer_get_time() < deadline) {
        if (inject_released_) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGI(TAG, "Injected %u-point gesture (hold %d ms, pressed=%d)",
             static_cast<unsigned>(points.size()), hold_ms, inject_pressed_ ? 1 : 0);
    return inject_pressed_;
}

std::string RichUiDisplay::DescribeUiState() const {
    const char* scene = "unknown";
    switch (scene_) {
        case UiScene::kBoot: scene = "boot"; break;
        case UiScene::kNetwork: scene = "network"; break;
        case UiScene::kActivating: scene = "activating"; break;
        case UiScene::kStandbyActive: scene = "standby"; break;
        case UiScene::kStandbyAmbient: scene = "ambient"; break;
        case UiScene::kConnecting: scene = "connecting"; break;
        case UiScene::kListening: scene = "listening"; break;
        case UiScene::kThinking: scene = "thinking"; break;
        case UiScene::kSpeaking: scene = "speaking"; break;
        case UiScene::kNotifying: scene = "notifying"; break;
        case UiScene::kUpgrading: scene = "upgrading"; break;
        case UiScene::kError: scene = "error"; break;
        case UiScene::kAudioTesting: scene = "audio_testing"; break;
    }
    const bool quick_open = quick_panel_ != nullptr && quick_panel_->IsOpen();
    const int quick_y = quick_panel_ != nullptr ? quick_panel_->CurrentY() : 0;
    const int quick_h = quick_panel_ != nullptr ? quick_panel_->PanelHeight() : 0;
    // Report the avatar head and the listening halo so concentricity can be
    // asserted instead of eyeballed from a screenshot.
    int head_x = 0, head_y = 0, head_w = 0, head_h = 0;
    if (avatar_ != nullptr) {
        avatar_->HeadBounds(head_x, head_y, head_w, head_h);
    }
    const int ring_x = pulse_ring_ != nullptr ? lv_obj_get_x(pulse_ring_) : 0;
    const int ring_y = pulse_ring_ != nullptr ? lv_obj_get_y(pulse_ring_) : 0;
    const int ring_w = pulse_ring_ != nullptr ? lv_obj_get_width(pulse_ring_) : 0;
    const int ring_h = pulse_ring_ != nullptr ? lv_obj_get_height(pulse_ring_) : 0;
    char buffer[768];
    snprintf(buffer, sizeof(buffer),
             "{\"scene\":\"%s\",\"quick_panel_open\":%s,\"quick_panel_y\":%d,"
             "\"quick_panel_h\":%d,\"screen_h\":%d,\"time_valid\":%s,"
             "\"avatar_head\":[%d,%d,%d,%d],\"pulse_ring\":[%d,%d,%d,%d],"
             "\"pulse_ring_radius\":%d,"
             "\"weather_valid\":%s,\"weather\":\"%s %.0fC %d%%\","
             "\"network_connected\":%s,\"ssid\":\"%s\","
             "\"emotion\":\"%s\",\"speaking\":%s,"
             "\"user_text\":\"%s\",\"assistant_text\":\"%s\","
             "\"brightness\":%d,\"volume\":%d,\"free_heap\":%u}",
             scene, quick_open ? "true" : "false", quick_y, quick_h, height_,
             time_.valid ? "true" : "false", head_x, head_y, head_w, head_h, ring_x, ring_y,
             ring_w, ring_h,
             pulse_ring_ != nullptr
                 ? static_cast<int>(lv_obj_get_style_radius(pulse_ring_, LV_PART_MAIN))
                 : 0,
             weather_.valid ? "true" : "false", weather_.condition.c_str(), weather_.temperature,
             weather_.humidity, network_connected_ ? "true" : "false", network_ssid_.c_str(),
             emotion_.c_str(), speaking_active_ ? "true" : "false", user_text_.c_str(),
             assistant_text_.c_str(), ReadBrightness(), ReadVolume(),
             static_cast<unsigned>(esp_get_free_heap_size()));
    return std::string(buffer);
}

}  // namespace richui
