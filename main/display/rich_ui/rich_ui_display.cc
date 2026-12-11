#include "rich_ui_display.h"

#include "application.h"
#include "assets/lang_config.h"
#include "audio_codec.h"
#include "board.h"
#include "lvgl_display/lvgl_font.h"
#include "ui_theme.h"

#include <esp_log.h>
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

namespace richui {
namespace {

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

    DisplayLockGuard lock(this);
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
    StyleText(label, color, &BUILTIN_TEXT_FONT);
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

    BuildStatusBar();
    BuildMainView();
    BuildAmbientView();
    BuildSystemView();
    BuildToast();
    BuildLowBatteryPopup();
    ApplyFonts();
    ApplyScene();
}

void RichUiDisplay::BuildStatusBar() {
    status_bar_ = CreateLayer(root_);
    lv_obj_set_pos(status_bar_, 0, 0);
    lv_obj_set_size(status_bar_, width_, kStatusBarHeight);
    lv_obj_set_style_bg_color(status_bar_, Color(kBgTop), 0);
    lv_obj_set_style_bg_opa(status_bar_, LV_OPA_80, 0);

    network_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(network_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(network_label_, LV_ALIGN_LEFT_MID, 8, 0);

    status_label_ = CreateLabel(status_bar_, kTextPrimary);
    lv_label_set_text(status_label_, Lang::Strings::INITIALIZING);
    lv_obj_align(status_label_, LV_ALIGN_CENTER, 0, 0);

    mute_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(mute_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(mute_label_, LV_ALIGN_RIGHT_MID, -52, 0);

    battery_label_ = CreateLabel(status_bar_, kTextSecondary);
    lv_obj_set_style_text_font(battery_label_, &BUILTIN_ICON_FONT, 0);
    lv_obj_align(battery_label_, LV_ALIGN_RIGHT_MID, -8, 0);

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
    lv_obj_align(notification_label_, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildAvatar(lv_obj_t* parent) {
    avatar_body_ = CreateLayer(parent);
    lv_obj_set_size(avatar_body_, 88, 38);
    lv_obj_align(avatar_body_, LV_ALIGN_TOP_LEFT, 30, 130);
    StylePanel(avatar_body_, kPanelRaised, 18);
    lv_obj_set_style_border_width(avatar_body_, 1, 0);
    lv_obj_set_style_border_color(avatar_body_, Color(kPanelStroke), 0);

    avatar_head_ = CreateLayer(parent);
    lv_obj_set_size(avatar_head_, 116, 88);
    lv_obj_align(avatar_head_, LV_ALIGN_TOP_LEFT, 16, 46);
    StylePanel(avatar_head_, kPanelRaised, 30);
    lv_obj_set_style_border_width(avatar_head_, 2, 0);
    lv_obj_set_style_border_color(avatar_head_, Color(kMint), 0);
    lv_obj_set_style_shadow_width(avatar_head_, 18, 0);
    lv_obj_set_style_shadow_color(avatar_head_, Color(kMint), 0);
    lv_obj_set_style_shadow_opa(avatar_head_, LV_OPA_20, 0);

    lv_obj_t* antenna = CreateLayer(parent);
    lv_obj_set_size(antenna, 8, 8);
    lv_obj_align(antenna, LV_ALIGN_TOP_LEFT, 70, 36);
    StylePanel(antenna, kMint, LV_RADIUS_CIRCLE);

    avatar_left_eye_ = CreateLayer(avatar_head_);
    lv_obj_set_size(avatar_left_eye_, 12, 16);
    lv_obj_align(avatar_left_eye_, LV_ALIGN_TOP_LEFT, 30, 30);
    StylePanel(avatar_left_eye_, kTextPrimary, 6);

    avatar_right_eye_ = CreateLayer(avatar_head_);
    lv_obj_set_size(avatar_right_eye_, 12, 16);
    lv_obj_align(avatar_right_eye_, LV_ALIGN_TOP_RIGHT, -30, 30);
    StylePanel(avatar_right_eye_, kTextPrimary, 6);

    avatar_mouth_ = CreateLayer(avatar_head_);
    lv_obj_set_size(avatar_mouth_, 34, 8);
    lv_obj_align(avatar_mouth_, LV_ALIGN_BOTTOM_MID, 0, -16);
    StylePanel(avatar_mouth_, kMint, 4);
}

void RichUiDisplay::BuildMainView() {
    main_view_ = CreateLayer(root_);
    lv_obj_set_pos(main_view_, 0, kContentY);
    lv_obj_set_size(main_view_, width_, kContentHeight);
    lv_obj_set_style_bg_opa(main_view_, LV_OPA_TRANSP, 0);

    BuildAvatar(main_view_);

    main_title_label_ = CreateLabel(main_view_, kTextPrimary);
    lv_obj_set_pos(main_title_label_, 146, 24);
    lv_obj_set_width(main_title_label_, 164);
    lv_label_set_long_mode(main_title_label_, LV_LABEL_LONG_WRAP);

    main_detail_label_ = CreateLabel(main_view_, kTextSecondary);
    lv_obj_set_pos(main_detail_label_, 146, 62);
    lv_obj_set_width(main_detail_label_, 164);
    lv_label_set_long_mode(main_detail_label_, LV_LABEL_LONG_WRAP);

    main_hint_label_ = CreateLabel(main_view_, kTextTertiary);
    lv_obj_set_size(main_hint_label_, 296, LV_SIZE_CONTENT);
    lv_obj_align(main_hint_label_, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_text_align(main_hint_label_, LV_TEXT_ALIGN_CENTER, 0);

    subtitle_box_ = CreateLayer(main_view_);
    lv_obj_set_pos(subtitle_box_, 10, 154);
    lv_obj_set_size(subtitle_box_, 300, 44);
    StylePanel(subtitle_box_, kPanel, 12, LV_OPA_90);
    lv_obj_set_style_border_width(subtitle_box_, 1, 0);
    lv_obj_set_style_border_color(subtitle_box_, Color(kPanelStroke), 0);
    lv_obj_set_style_pad_all(subtitle_box_, 6, 0);

    user_text_label_ = CreateLabel(subtitle_box_, kTextSecondary);
    lv_obj_set_width(user_text_label_, 288);
    lv_label_set_long_mode(user_text_label_, LV_LABEL_LONG_DOT);
    lv_obj_align(user_text_label_, LV_ALIGN_TOP_LEFT, 0, 0);

    assistant_text_label_ = CreateLabel(subtitle_box_, kTextPrimary);
    lv_obj_set_width(assistant_text_label_, 288);
    lv_label_set_long_mode(assistant_text_label_, LV_LABEL_LONG_DOT);
    lv_obj_align(assistant_text_label_, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_add_flag(subtitle_box_, LV_OBJ_FLAG_HIDDEN);
}

void RichUiDisplay::BuildAmbientView() {
    ambient_view_ = CreateLayer(root_);
    lv_obj_set_pos(ambient_view_, 0, kContentY);
    lv_obj_set_size(ambient_view_, width_, kContentHeight);
    lv_obj_set_style_bg_opa(ambient_view_, LV_OPA_TRANSP, 0);

    ambient_clock_label_ = CreateLabel(ambient_view_, kTextPrimary);
    lv_obj_set_pos(ambient_clock_label_, 18, 10);
    lv_obj_set_width(ambient_clock_label_, 170);
    lv_obj_set_style_text_align(ambient_clock_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_clock_label_, "--:--");
    if (BUILTIN_TEXT_FONT.line_height > 0) {
        lv_obj_set_style_transform_scale(ambient_clock_label_, 512, 0);
    }

    ambient_date_label_ = CreateLabel(ambient_view_, kTextSecondary);
    lv_obj_set_pos(ambient_date_label_, 18, 86);
    lv_obj_set_width(ambient_date_label_, 170);
    lv_obj_set_style_text_align(ambient_date_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_date_label_, "---- / -- / --");

    ambient_city_label_ = CreateLabel(ambient_view_, kTextSecondary);
    lv_obj_set_pos(ambient_city_label_, 214, 18);
    lv_obj_set_width(ambient_city_label_, 88);
    lv_obj_set_style_text_align(ambient_city_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_city_label_, CONFIG_RICH_UI_WEATHER_CITY);

    lv_obj_t* weather_card = CreateLayer(ambient_view_);
    lv_obj_set_pos(weather_card, 192, 42);
    lv_obj_set_size(weather_card, 116, 104);
    StylePanel(weather_card, kPanel, 14, LV_OPA_90);
    lv_obj_set_style_border_width(weather_card, 1, 0);
    lv_obj_set_style_border_color(weather_card, Color(kPanelStroke), 0);

    ambient_weather_label_ = CreateLabel(weather_card, kTextPrimary);
    lv_obj_set_pos(ambient_weather_label_, 8, 12);
    lv_obj_set_width(ambient_weather_label_, 100);
    lv_obj_set_style_text_align(ambient_weather_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_weather_label_, "--°");

    ambient_range_label_ = CreateLabel(weather_card, kTextSecondary);
    lv_obj_set_pos(ambient_range_label_, 8, 54);
    lv_obj_set_width(ambient_range_label_, 100);
    lv_obj_set_style_text_align(ambient_range_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ambient_range_label_, "-- / --");

    ambient_mini_avatar_ = CreateLayer(ambient_view_);
    lv_obj_set_size(ambient_mini_avatar_, 44, 34);
    lv_obj_align(ambient_mini_avatar_, LV_ALIGN_BOTTOM_RIGHT, -18, -18);
    StylePanel(ambient_mini_avatar_, kPanelRaised, 12);
    lv_obj_set_style_border_width(ambient_mini_avatar_, 1, 0);
    lv_obj_set_style_border_color(ambient_mini_avatar_, Color(kMint), 0);

    lv_obj_t* left_eye = CreateLayer(ambient_mini_avatar_);
    lv_obj_set_size(left_eye, 5, 7);
    lv_obj_align(left_eye, LV_ALIGN_TOP_LEFT, 11, 10);
    StylePanel(left_eye, kTextPrimary, 3);

    lv_obj_t* right_eye = CreateLayer(ambient_mini_avatar_);
    lv_obj_set_size(right_eye, 5, 7);
    lv_obj_align(right_eye, LV_ALIGN_TOP_RIGHT, -11, 10);
    StylePanel(right_eye, kTextPrimary, 3);

    lv_obj_t* mouth = CreateLayer(ambient_mini_avatar_);
    lv_obj_set_size(mouth, 14, 4);
    lv_obj_align(mouth, LV_ALIGN_BOTTOM_MID, 0, -6);
    StylePanel(mouth, kMint, 2);

    lv_obj_t* hint = CreateLabel(ambient_view_, kTextTertiary);
    lv_obj_set_size(hint, 180, LV_SIZE_CONTENT);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_LEFT, 18, -18);
    lv_label_set_text(hint, "Tap weather to refresh");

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
    lv_obj_align(toast_, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_opa(toast_, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(toast_, LV_OBJ_FLAG_CLICKABLE);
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

void RichUiDisplay::ApplyFonts() {
    const lv_font_t* text_font = &BUILTIN_TEXT_FONT;
    if (current_theme_ != nullptr) {
        auto theme_font = current_theme_->GetTextFont();
        if (theme_font != nullptr && theme_font->font() != nullptr) {
            text_font = theme_font->font();
        }
    }

    const std::vector<lv_obj_t*> labels = {
        status_label_,       notification_label_,   main_title_label_,      main_detail_label_,
        main_hint_label_,    user_text_label_,      assistant_text_label_,  ambient_clock_label_,
        ambient_date_label_, ambient_city_label_,   ambient_weather_label_, ambient_range_label_,
        system_title_label_, system_message_label_, system_code_label_,     system_progress_label_,
        low_battery_label_,
    };
    for (lv_obj_t* label : labels) {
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
        lv_obj_move_foreground(active_view);
    }
    if (toast_ != nullptr) {
        lv_obj_move_foreground(toast_);
    }
    if (low_battery_popup_ != nullptr) {
        lv_obj_move_foreground(low_battery_popup_);
    }

    switch (scene_) {
        case UiScene::kStandbyActive:
            SetSceneTitle(Lang::Strings::STANDBY, status_text_.c_str(),
                          "Press BOOT or say the wake word");
            break;
        case UiScene::kConnecting:
            SetSceneTitle(Lang::Strings::CONNECTING, status_text_.c_str(),
                          "Connecting to the voice service");
            break;
        case UiScene::kListening:
            SetSceneTitle(Lang::Strings::LISTENING, status_text_.c_str(), "Speak now");
            break;
        case UiScene::kThinking:
            SetSceneTitle(Lang::Strings::PLEASE_WAIT, status_text_.c_str(), "Preparing the answer");
            break;
        case UiScene::kSpeaking:
        case UiScene::kNotifying:
            SetSceneTitle(Lang::Strings::SPEAKING, status_text_.c_str(), "");
            break;
        default:
            break;
    }

    if (subtitle_box_ != nullptr) {
        bool show =
            !subtitle_hidden_ && (scene_ == UiScene::kListening || scene_ == UiScene::kThinking ||
                                  scene_ == UiScene::kSpeaking);
        if (show) {
            lv_obj_remove_flag(subtitle_box_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(subtitle_box_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    UpdateSubtitleLabels();
    UpdateAmbientLabels();
    UpdateSystemLabels();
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
    UpdateSystemLabels();
}

void RichUiDisplay::SetSpeakingActive(bool active) {
    DisplayLockGuard lock(this);
    speaking_active_ = active;
    if (avatar_mouth_ != nullptr) {
        lv_obj_set_width(avatar_mouth_, active ? 46 : 34);
        lv_obj_set_height(avatar_mouth_, active ? 16 : 8);
        lv_obj_set_style_bg_color(avatar_mouth_, Color(active ? kIndigo : kMint), 0);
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
            char buffer[28];
            snprintf(buffer, sizeof(buffer), "%04d / %02d / %02d", time_.year, time_.month,
                     time_.day);
            lv_label_set_text(ambient_date_label_, buffer);
        } else {
            lv_label_set_text(ambient_date_label_, "---- / -- / --");
        }
    }

    if (ambient_city_label_ != nullptr) {
        const char* city =
            weather_.city.empty() ? CONFIG_RICH_UI_WEATHER_CITY : weather_.city.c_str();
        lv_label_set_text(ambient_city_label_, city);
    }

    if (ambient_weather_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[16];
            snprintf(buffer, sizeof(buffer), "%.0f°C", weather_.temperature);
            lv_label_set_text(ambient_weather_label_, buffer);
        } else {
            lv_label_set_text(ambient_weather_label_, "--°");
        }
    }

    if (ambient_range_label_ != nullptr) {
        if (weather_.valid) {
            char buffer[28];
            snprintf(buffer, sizeof(buffer), "%.0f / %.0f", weather_.temperature_min,
                     weather_.temperature_max);
            lv_label_set_text(ambient_range_label_, buffer);
        } else {
            lv_label_set_text(ambient_range_label_, "-- / --");
        }
    }
}

void RichUiDisplay::UpdateSystemLabels() {
    if (system_title_label_ == nullptr || system_message_label_ == nullptr) {
        return;
    }

    const char* title = Lang::Strings::INITIALIZING;
    const char* icon = MATERIAL_SYMBOLS_ROBOT_2;
    switch (scene_) {
        case UiScene::kBoot:
            title = "XiaoZhi";
            break;
        case UiScene::kNetwork:
            title = network_connected_ ? Lang::Strings::CONNECTION_SUCCESSFUL
                                       : Lang::Strings::CONNECTING;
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
            title = "Audio Test";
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

    bool show_progress = scene_ == UiScene::kUpgrading && upgrade_percent_ >= 0;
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

void RichUiDisplay::SetStatus(const char* status) {
    DisplayLockGuard lock(this);
    status_text_ = status != nullptr ? status : "";
    if (status_label_ != nullptr) {
        lv_label_set_text(status_label_, status_text_.c_str());
        lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }
    if (scene_ == UiScene::kStandbyActive || scene_ == UiScene::kConnecting ||
        scene_ == UiScene::kListening || scene_ == UiScene::kThinking ||
        scene_ == UiScene::kSpeaking || scene_ == UiScene::kNotifying) {
        ApplyScene();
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
    if (notification_label_ == nullptr || status_label_ == nullptr) {
        return;
    }

    lv_label_set_text(notification_label_, notification_text_.c_str());
    lv_obj_remove_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);

    esp_timer_stop(notification_timer_);
    esp_timer_start_once(notification_timer_, static_cast<uint64_t>(duration_ms) * 1000);
}

bool RichUiDisplay::SetEmotion(const char* emotion) {
    DisplayLockGuard lock(this);
    emotion_ = emotion != nullptr ? emotion : "neutral";

    bool happy = emotion_ == "happy" || emotion_ == "laughing" || emotion_ == "funny";
    bool sad = emotion_ == "sad" || emotion_ == "crying" || emotion_ == "cancel";
    bool thinking = emotion_ == "thinking";
    if (avatar_mouth_ != nullptr) {
        lv_obj_set_width(avatar_mouth_, happy ? 42 : (thinking ? 20 : 34));
        lv_obj_set_height(avatar_mouth_, thinking ? 6 : 8);
        lv_obj_set_style_bg_color(avatar_mouth_, Color(sad ? kCoral : kMint), 0);
    }
    if (avatar_left_eye_ != nullptr && avatar_right_eye_ != nullptr) {
        lv_obj_set_height(avatar_left_eye_, emotion_ == "sleepy" ? 4 : 16);
        lv_obj_set_height(avatar_right_eye_, emotion_ == "sleepy" ? 4 : 16);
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
        assistant_text_ = std::move(text);
    } else if (role_name == "system" && !text.empty()) {
        status_text_ = std::move(text);
        if (status_label_ != nullptr) {
            lv_label_set_text(status_label_, status_text_.c_str());
        }
    }
    UpdateSubtitleLabels();
    UpdateSystemLabels();
}

void RichUiDisplay::RemoveChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    std::string role_name = role != nullptr ? role : "";
    std::string text = content != nullptr ? content : "";
    if (role_name == "user" && user_text_ == text) {
        user_text_.clear();
    } else if (role_name == "assistant" && assistant_text_ == text) {
        assistant_text_.clear();
    }
    UpdateSubtitleLabels();
}

void RichUiDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);
    user_text_.clear();
    assistant_text_.clear();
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

        if (codec != nullptr && mute_label_ != nullptr) {
            bool muted = codec->output_volume() == 0;
            if (muted != muted_) {
                muted_ = muted;
                lv_label_set_text(mute_label_, muted ? MATERIAL_SYMBOLS_VOLUME_OFF : "");
            }
        }

        if (app.GetDeviceState() == kDeviceStateIdle && status_label_ != nullptr && !time_.valid) {
            time_t now = time(nullptr);
            struct tm local = {};
            localtime_r(&now, &local);
            if (local.tm_year >= 2025 - 1900) {
                char buffer[16];
                strftime(buffer, sizeof(buffer), "%H:%M", &local);
                lv_label_set_text(status_label_, buffer);
            }
        }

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
                int index = battery_level <= 0
                                ? 0
                                : (battery_level >= 100 ? 7 : 1 + ((battery_level - 1) * 6 / 99));
                icon = levels[index];
            }

            if (battery_label_ != nullptr && battery_icon_ != icon) {
                battery_icon_ = icon;
                lv_label_set_text(battery_label_, icon);
            }

            if (low_battery_popup_ != nullptr && !update_all) {
                bool low = discharging && battery_level <= 0;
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
        }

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

}  // namespace richui
