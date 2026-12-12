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
    // Shrinks the root to the union of its parts, so callers align and centre
    // the visible glyph instead of the design canvas. Called from SetKind().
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
