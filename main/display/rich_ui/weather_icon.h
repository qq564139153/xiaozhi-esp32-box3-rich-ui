#pragma once

#include "ui_types.h"

#include <lvgl.h>

namespace richui {

class WeatherIconWidget {
public:
    WeatherIconWidget() = default;
    ~WeatherIconWidget();

    void Create(lv_obj_t* parent, int size);
    void Destroy();
    void SetKind(UiWeatherKind kind, bool is_day = true);
    lv_obj_t* root() const { return root_; }

private:
    lv_obj_t* AddPart(lv_obj_t* parent, int x, int y, int width, int height, uint32_t color,
                      int radius);
    // 把 root 收缩到各部件的并集，让调用方对齐、居中的是看得见的字形
    // 而不是设计画布。由 SetKind() 调用。
    void TrimToInk();
    void DrawSun();
    void DrawCloud();
    void DrawRain();
    void DrawSnow();
    void DrawFog();
    void DrawThunder();

    lv_obj_t* root_ = nullptr;
    int size_ = 48;
    UiWeatherKind kind_ = UiWeatherKind::kUnknown;
    bool is_day_ = true;
};

}  // namespace richui
