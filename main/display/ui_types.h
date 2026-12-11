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
    int weekday = 0;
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
    std::string updated;
};

struct UiActivationInfo {
    std::string code;
    std::string message;
};
