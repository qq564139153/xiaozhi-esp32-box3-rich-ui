#include "weather_icon.h"

#include "ui_theme.h"

#include <algorithm>

namespace richui {

WeatherIconWidget::~WeatherIconWidget() { Destroy(); }

lv_obj_t* WeatherIconWidget::AddPart(lv_obj_t* parent, int x, int y, int width, int height,
                                     uint32_t color, int radius) {
    lv_obj_t* part = lv_obj_create(parent);
    lv_obj_remove_style_all(part);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(part, x, y);
    lv_obj_set_size(part, width, height);
    lv_obj_set_style_bg_color(part, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(part, radius, 0);
    lv_obj_set_style_border_width(part, 0, 0);
    lv_obj_set_style_pad_all(part, 0, 0);
    return part;
}

void WeatherIconWidget::Create(lv_obj_t* parent, int size) {
    Destroy();
    size_ = size;
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(root_, size_, size_);
    SetKind(kind_, is_day_);
}

void WeatherIconWidget::Destroy() { root_ = nullptr; }

void WeatherIconWidget::SetKind(UiWeatherKind kind, bool is_day) {
    kind_ = kind;
    is_day_ = is_day;
    if (root_ == nullptr) {
        return;
    }
    lv_obj_clean(root_);

    switch (kind_) {
        case UiWeatherKind::kSunny:
            DrawSun();
            break;
        case UiWeatherKind::kPartlyCloudy:
            DrawSun();
            DrawCloud();
            break;
        case UiWeatherKind::kCloudy:
            DrawCloud();
            break;
        case UiWeatherKind::kFog:
            DrawCloud();
            DrawFog();
            break;
        case UiWeatherKind::kDrizzle:
            DrawCloud();
            DrawRain();
            break;
        case UiWeatherKind::kRain:
            DrawCloud();
            DrawRain();
            break;
        case UiWeatherKind::kSnow:
            DrawCloud();
            DrawSnow();
            break;
        case UiWeatherKind::kThunder:
            DrawCloud();
            DrawThunder();
            break;
        case UiWeatherKind::kUnknown:
        default:
            AddPart(root_, size_ / 3, size_ / 3, size_ / 3, size_ / 3, kTextTertiary, size_ / 6);
            break;
    }
}

void WeatherIconWidget::DrawSun() {
    int sun = size_ * 2 / 5;
    AddPart(root_, size_ / 8, size_ / 10, sun, sun, is_day_ ? kAmber : kIndigo, LV_RADIUS_CIRCLE);
}

void WeatherIconWidget::DrawCloud() {
    int cloud_color = is_day_ ? kTextSecondary : kTextTertiary;
    int y = size_ / 2;
    AddPart(root_, size_ / 7, y, size_ * 3 / 5, size_ / 5, cloud_color, size_ / 10);
    AddPart(root_, size_ * 2 / 5, y - size_ / 8, size_ / 3, size_ / 3, cloud_color,
            LV_RADIUS_CIRCLE);
    AddPart(root_, size_ / 4, y - size_ / 10, size_ / 3, size_ / 3, cloud_color, LV_RADIUS_CIRCLE);
}

void WeatherIconWidget::DrawRain() {
    int y = size_ * 7 / 10;
    for (int i = 0; i < 3; ++i) {
        AddPart(root_, size_ / 3 + i * size_ / 6, y, size_ / 16, size_ / 5, kIndigo, size_ / 20);
    }
}

void WeatherIconWidget::DrawSnow() {
    int dot = size_ / 9;
    int y = size_ * 7 / 10;
    for (int i = 0; i < 3; ++i) {
        AddPart(root_, size_ / 3 + i * size_ / 6, y, dot, dot, kTextPrimary, LV_RADIUS_CIRCLE);
    }
}

void WeatherIconWidget::DrawFog() {
    int y = size_ * 3 / 4;
    for (int i = 0; i < 3; ++i) {
        AddPart(root_, size_ / 6 + i * size_ / 12, y + i * size_ / 12, size_ * 2 / 3,
                std::max(2, size_ / 24), kTextSecondary, size_ / 30);
    }
}

void WeatherIconWidget::DrawThunder() {
    int x = size_ / 2;
    int y = size_ * 2 / 3;
    AddPart(root_, x, y, size_ / 8, size_ / 4, kAmber, size_ / 30);
    AddPart(root_, x - size_ / 12, y + size_ / 5, size_ / 5, size_ / 8, kAmber, size_ / 30);
}

}  // namespace richui
