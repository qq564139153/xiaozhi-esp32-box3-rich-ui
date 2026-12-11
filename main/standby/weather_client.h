#pragma once

#include "ui_types.h"

class WeatherClient {
public:
    bool Fetch(UiWeatherInfo& out) const;

    static UiWeatherKind KindFromWmo(int code);
    static const char* ConditionFromWmo(int code);
};
