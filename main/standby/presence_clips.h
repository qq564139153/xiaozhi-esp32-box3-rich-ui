#pragma once

// 自动生成：scripts/gen-presence-clips.py -- 请勿手改。
//
// 片段来自 main/assets/presence/*.ogg，由 main/CMakeLists.txt 编进固件。
// 片段文字定义在 main/standby/presence_content.cc 的 kFragments[]，本表由
// 同一脚本解析该文件得到，因此文字与语音不会各走各的。
// kFragmentClips 的下标就是 PresenceFragment 枚举值。

#include <array>
#include <cstddef>
#include <string_view>

namespace presence {

// kCity 片段念的城市名（构建时取自 CONFIG_RICH_UI_WEATHER_CITY）。
// 设备端发现当前配置的城市与它不一致时，不说城市。
inline constexpr const char* kCityText = "广州";

extern const char ogg_presence_greet_morning_start[] asm("_binary_presence_greet_morning_ogg_start");
extern const char ogg_presence_greet_morning_end[] asm("_binary_presence_greet_morning_ogg_end");
// kGreetMorning: 早上好，
inline const std::string_view kClip0 {
    static_cast<const char*>(ogg_presence_greet_morning_start),
    static_cast<size_t>(ogg_presence_greet_morning_end - ogg_presence_greet_morning_start)
};

extern const char ogg_presence_greet_forenoon_start[] asm("_binary_presence_greet_forenoon_ogg_start");
extern const char ogg_presence_greet_forenoon_end[] asm("_binary_presence_greet_forenoon_ogg_end");
// kGreetForenoon: 上午好，
inline const std::string_view kClip1 {
    static_cast<const char*>(ogg_presence_greet_forenoon_start),
    static_cast<size_t>(ogg_presence_greet_forenoon_end - ogg_presence_greet_forenoon_start)
};

extern const char ogg_presence_greet_noon_start[] asm("_binary_presence_greet_noon_ogg_start");
extern const char ogg_presence_greet_noon_end[] asm("_binary_presence_greet_noon_ogg_end");
// kGreetNoon: 中午好，
inline const std::string_view kClip2 {
    static_cast<const char*>(ogg_presence_greet_noon_start),
    static_cast<size_t>(ogg_presence_greet_noon_end - ogg_presence_greet_noon_start)
};

extern const char ogg_presence_greet_afternoon_start[] asm("_binary_presence_greet_afternoon_ogg_start");
extern const char ogg_presence_greet_afternoon_end[] asm("_binary_presence_greet_afternoon_ogg_end");
// kGreetAfternoon: 下午好，
inline const std::string_view kClip3 {
    static_cast<const char*>(ogg_presence_greet_afternoon_start),
    static_cast<size_t>(ogg_presence_greet_afternoon_end - ogg_presence_greet_afternoon_start)
};

extern const char ogg_presence_greet_evening_start[] asm("_binary_presence_greet_evening_ogg_start");
extern const char ogg_presence_greet_evening_end[] asm("_binary_presence_greet_evening_ogg_end");
// kGreetEvening: 晚上好，
inline const std::string_view kClip4 {
    static_cast<const char*>(ogg_presence_greet_evening_start),
    static_cast<size_t>(ogg_presence_greet_evening_end - ogg_presence_greet_evening_start)
};

extern const char ogg_presence_greet_late_night_start[] asm("_binary_presence_greet_late_night_ogg_start");
extern const char ogg_presence_greet_late_night_end[] asm("_binary_presence_greet_late_night_ogg_end");
// kGreetLateNight: 夜深了，
inline const std::string_view kClip5 {
    static_cast<const char*>(ogg_presence_greet_late_night_start),
    static_cast<size_t>(ogg_presence_greet_late_night_end - ogg_presence_greet_late_night_start)
};

extern const char ogg_presence_greet_hello_start[] asm("_binary_presence_greet_hello_ogg_start");
extern const char ogg_presence_greet_hello_end[] asm("_binary_presence_greet_hello_ogg_end");
// kGreetHello: 你好呀，
inline const std::string_view kClip6 {
    static_cast<const char*>(ogg_presence_greet_hello_start),
    static_cast<size_t>(ogg_presence_greet_hello_end - ogg_presence_greet_hello_start)
};

extern const char ogg_presence_city_start[] asm("_binary_presence_city_ogg_start");
extern const char ogg_presence_city_end[] asm("_binary_presence_city_ogg_end");
// kCity: 广州
inline const std::string_view kClip7 {
    static_cast<const char*>(ogg_presence_city_start),
    static_cast<size_t>(ogg_presence_city_end - ogg_presence_city_start)
};

extern const char ogg_presence_wx_sunny_start[] asm("_binary_presence_wx_sunny_ogg_start");
extern const char ogg_presence_wx_sunny_end[] asm("_binary_presence_wx_sunny_ogg_end");
// kWxSunny: 现在天气晴朗，
inline const std::string_view kClip8 {
    static_cast<const char*>(ogg_presence_wx_sunny_start),
    static_cast<size_t>(ogg_presence_wx_sunny_end - ogg_presence_wx_sunny_start)
};

extern const char ogg_presence_wx_partly_cloudy_start[] asm("_binary_presence_wx_partly_cloudy_ogg_start");
extern const char ogg_presence_wx_partly_cloudy_end[] asm("_binary_presence_wx_partly_cloudy_ogg_end");
// kWxPartlyCloudy: 现在晴间多云，
inline const std::string_view kClip9 {
    static_cast<const char*>(ogg_presence_wx_partly_cloudy_start),
    static_cast<size_t>(ogg_presence_wx_partly_cloudy_end - ogg_presence_wx_partly_cloudy_start)
};

extern const char ogg_presence_wx_cloudy_start[] asm("_binary_presence_wx_cloudy_ogg_start");
extern const char ogg_presence_wx_cloudy_end[] asm("_binary_presence_wx_cloudy_ogg_end");
// kWxCloudy: 现在是阴天，
inline const std::string_view kClip10 {
    static_cast<const char*>(ogg_presence_wx_cloudy_start),
    static_cast<size_t>(ogg_presence_wx_cloudy_end - ogg_presence_wx_cloudy_start)
};

extern const char ogg_presence_wx_fog_start[] asm("_binary_presence_wx_fog_ogg_start");
extern const char ogg_presence_wx_fog_end[] asm("_binary_presence_wx_fog_ogg_end");
// kWxFog: 现在有雾，
inline const std::string_view kClip11 {
    static_cast<const char*>(ogg_presence_wx_fog_start),
    static_cast<size_t>(ogg_presence_wx_fog_end - ogg_presence_wx_fog_start)
};

extern const char ogg_presence_wx_drizzle_start[] asm("_binary_presence_wx_drizzle_ogg_start");
extern const char ogg_presence_wx_drizzle_end[] asm("_binary_presence_wx_drizzle_ogg_end");
// kWxDrizzle: 现在飘着小雨，
inline const std::string_view kClip12 {
    static_cast<const char*>(ogg_presence_wx_drizzle_start),
    static_cast<size_t>(ogg_presence_wx_drizzle_end - ogg_presence_wx_drizzle_start)
};

extern const char ogg_presence_wx_rain_start[] asm("_binary_presence_wx_rain_ogg_start");
extern const char ogg_presence_wx_rain_end[] asm("_binary_presence_wx_rain_ogg_end");
// kWxRain: 现在在下雨，
inline const std::string_view kClip13 {
    static_cast<const char*>(ogg_presence_wx_rain_start),
    static_cast<size_t>(ogg_presence_wx_rain_end - ogg_presence_wx_rain_start)
};

extern const char ogg_presence_wx_snow_start[] asm("_binary_presence_wx_snow_ogg_start");
extern const char ogg_presence_wx_snow_end[] asm("_binary_presence_wx_snow_ogg_end");
// kWxSnow: 现在在下雪，
inline const std::string_view kClip14 {
    static_cast<const char*>(ogg_presence_wx_snow_start),
    static_cast<size_t>(ogg_presence_wx_snow_end - ogg_presence_wx_snow_start)
};

extern const char ogg_presence_wx_thunder_start[] asm("_binary_presence_wx_thunder_ogg_start");
extern const char ogg_presence_wx_thunder_end[] asm("_binary_presence_wx_thunder_ogg_end");
// kWxThunder: 现在有雷雨，
inline const std::string_view kClip15 {
    static_cast<const char*>(ogg_presence_wx_thunder_start),
    static_cast<size_t>(ogg_presence_wx_thunder_end - ogg_presence_wx_thunder_start)
};

extern const char ogg_presence_temp_cold_start[] asm("_binary_presence_temp_cold_ogg_start");
extern const char ogg_presence_temp_cold_end[] asm("_binary_presence_temp_cold_ogg_end");
// kTempCold: 气温很低，
inline const std::string_view kClip16 {
    static_cast<const char*>(ogg_presence_temp_cold_start),
    static_cast<size_t>(ogg_presence_temp_cold_end - ogg_presence_temp_cold_start)
};

extern const char ogg_presence_temp_cool_start[] asm("_binary_presence_temp_cool_ogg_start");
extern const char ogg_presence_temp_cool_end[] asm("_binary_presence_temp_cool_ogg_end");
// kTempCool: 有点凉，
inline const std::string_view kClip17 {
    static_cast<const char*>(ogg_presence_temp_cool_start),
    static_cast<size_t>(ogg_presence_temp_cool_end - ogg_presence_temp_cool_start)
};

extern const char ogg_presence_temp_comfort_start[] asm("_binary_presence_temp_comfort_ogg_start");
extern const char ogg_presence_temp_comfort_end[] asm("_binary_presence_temp_comfort_ogg_end");
// kTempComfort: 温度舒适，
inline const std::string_view kClip18 {
    static_cast<const char*>(ogg_presence_temp_comfort_start),
    static_cast<size_t>(ogg_presence_temp_comfort_end - ogg_presence_temp_comfort_start)
};

extern const char ogg_presence_temp_warm_start[] asm("_binary_presence_temp_warm_ogg_start");
extern const char ogg_presence_temp_warm_end[] asm("_binary_presence_temp_warm_ogg_end");
// kTempWarm: 有点热，
inline const std::string_view kClip19 {
    static_cast<const char*>(ogg_presence_temp_warm_start),
    static_cast<size_t>(ogg_presence_temp_warm_end - ogg_presence_temp_warm_start)
};

extern const char ogg_presence_temp_hot_start[] asm("_binary_presence_temp_hot_ogg_start");
extern const char ogg_presence_temp_hot_end[] asm("_binary_presence_temp_hot_ogg_end");
// kTempHot: 气温很高，
inline const std::string_view kClip20 {
    static_cast<const char*>(ogg_presence_temp_hot_start),
    static_cast<size_t>(ogg_presence_temp_hot_end - ogg_presence_temp_hot_start)
};

extern const char ogg_presence_adv_rain_a_start[] asm("_binary_presence_adv_rain_a_ogg_start");
extern const char ogg_presence_adv_rain_a_end[] asm("_binary_presence_adv_rain_a_ogg_end");
// kAdvRainA: 出门记得带伞。
inline const std::string_view kClip21 {
    static_cast<const char*>(ogg_presence_adv_rain_a_start),
    static_cast<size_t>(ogg_presence_adv_rain_a_end - ogg_presence_adv_rain_a_start)
};

extern const char ogg_presence_adv_rain_b_start[] asm("_binary_presence_adv_rain_b_ogg_start");
extern const char ogg_presence_adv_rain_b_end[] asm("_binary_presence_adv_rain_b_ogg_end");
// kAdvRainB: 路上湿滑，小心一点。
inline const std::string_view kClip22 {
    static_cast<const char*>(ogg_presence_adv_rain_b_start),
    static_cast<size_t>(ogg_presence_adv_rain_b_end - ogg_presence_adv_rain_b_start)
};

extern const char ogg_presence_adv_maybe_rain_start[] asm("_binary_presence_adv_maybe_rain_ogg_start");
extern const char ogg_presence_adv_maybe_rain_end[] asm("_binary_presence_adv_maybe_rain_ogg_end");
// kAdvMaybeRain: 待会儿可能下雨，带把伞吧。
inline const std::string_view kClip23 {
    static_cast<const char*>(ogg_presence_adv_maybe_rain_start),
    static_cast<size_t>(ogg_presence_adv_maybe_rain_end - ogg_presence_adv_maybe_rain_start)
};

extern const char ogg_presence_adv_snow_start[] asm("_binary_presence_adv_snow_ogg_start");
extern const char ogg_presence_adv_snow_end[] asm("_binary_presence_adv_snow_ogg_end");
// kAdvSnow: 路上滑，出门慢一点。
inline const std::string_view kClip24 {
    static_cast<const char*>(ogg_presence_adv_snow_start),
    static_cast<size_t>(ogg_presence_adv_snow_end - ogg_presence_adv_snow_start)
};

extern const char ogg_presence_adv_fog_start[] asm("_binary_presence_adv_fog_ogg_start");
extern const char ogg_presence_adv_fog_end[] asm("_binary_presence_adv_fog_ogg_end");
// kAdvFog: 能见度低，出行注意安全。
inline const std::string_view kClip25 {
    static_cast<const char*>(ogg_presence_adv_fog_start),
    static_cast<size_t>(ogg_presence_adv_fog_end - ogg_presence_adv_fog_start)
};

extern const char ogg_presence_adv_thunder_start[] asm("_binary_presence_adv_thunder_ogg_start");
extern const char ogg_presence_adv_thunder_end[] asm("_binary_presence_adv_thunder_ogg_end");
// kAdvThunder: 打雷时尽量待在室内。
inline const std::string_view kClip26 {
    static_cast<const char*>(ogg_presence_adv_thunder_start),
    static_cast<size_t>(ogg_presence_adv_thunder_end - ogg_presence_adv_thunder_start)
};

extern const char ogg_presence_adv_hot_a_start[] asm("_binary_presence_adv_hot_a_ogg_start");
extern const char ogg_presence_adv_hot_a_end[] asm("_binary_presence_adv_hot_a_ogg_end");
// kAdvHotA: 注意防晒，多喝点水。
inline const std::string_view kClip27 {
    static_cast<const char*>(ogg_presence_adv_hot_a_start),
    static_cast<size_t>(ogg_presence_adv_hot_a_end - ogg_presence_adv_hot_a_start)
};

extern const char ogg_presence_adv_hot_b_start[] asm("_binary_presence_adv_hot_b_ogg_start");
extern const char ogg_presence_adv_hot_b_end[] asm("_binary_presence_adv_hot_b_ogg_end");
// kAdvHotB: 别中暑，记得补水。
inline const std::string_view kClip28 {
    static_cast<const char*>(ogg_presence_adv_hot_b_start),
    static_cast<size_t>(ogg_presence_adv_hot_b_end - ogg_presence_adv_hot_b_start)
};

extern const char ogg_presence_adv_cold_start[] asm("_binary_presence_adv_cold_ogg_start");
extern const char ogg_presence_adv_cold_end[] asm("_binary_presence_adv_cold_ogg_end");
// kAdvCold: 多穿一点，别着凉。
inline const std::string_view kClip29 {
    static_cast<const char*>(ogg_presence_adv_cold_start),
    static_cast<size_t>(ogg_presence_adv_cold_end - ogg_presence_adv_cold_start)
};

extern const char ogg_presence_adv_cool_start[] asm("_binary_presence_adv_cool_ogg_start");
extern const char ogg_presence_adv_cool_end[] asm("_binary_presence_adv_cool_ogg_end");
// kAdvCool: 出门加件外套吧。
inline const std::string_view kClip30 {
    static_cast<const char*>(ogg_presence_adv_cool_start),
    static_cast<size_t>(ogg_presence_adv_cool_end - ogg_presence_adv_cool_start)
};

extern const char ogg_presence_adv_late_night_start[] asm("_binary_presence_adv_late_night_ogg_start");
extern const char ogg_presence_adv_late_night_end[] asm("_binary_presence_adv_late_night_ogg_end");
// kAdvLateNight: 时间不早了，早点休息吧。
inline const std::string_view kClip31 {
    static_cast<const char*>(ogg_presence_adv_late_night_start),
    static_cast<size_t>(ogg_presence_adv_late_night_end - ogg_presence_adv_late_night_start)
};

extern const char ogg_presence_adv_morning_start[] asm("_binary_presence_adv_morning_ogg_start");
extern const char ogg_presence_adv_morning_end[] asm("_binary_presence_adv_morning_ogg_end");
// kAdvMorning: 新的一天，加油。
inline const std::string_view kClip32 {
    static_cast<const char*>(ogg_presence_adv_morning_start),
    static_cast<size_t>(ogg_presence_adv_morning_end - ogg_presence_adv_morning_start)
};

extern const char ogg_presence_adv_noon_start[] asm("_binary_presence_adv_noon_ogg_start");
extern const char ogg_presence_adv_noon_end[] asm("_binary_presence_adv_noon_ogg_end");
// kAdvNoon: 记得按时吃午饭。
inline const std::string_view kClip33 {
    static_cast<const char*>(ogg_presence_adv_noon_start),
    static_cast<size_t>(ogg_presence_adv_noon_end - ogg_presence_adv_noon_start)
};

extern const char ogg_presence_adv_evening_start[] asm("_binary_presence_adv_evening_ogg_start");
extern const char ogg_presence_adv_evening_end[] asm("_binary_presence_adv_evening_ogg_end");
// kAdvEvening: 辛苦一天了，好好放松。
inline const std::string_view kClip34 {
    static_cast<const char*>(ogg_presence_adv_evening_start),
    static_cast<size_t>(ogg_presence_adv_evening_end - ogg_presence_adv_evening_start)
};

extern const char ogg_presence_adv_weekend_start[] asm("_binary_presence_adv_weekend_ogg_start");
extern const char ogg_presence_adv_weekend_end[] asm("_binary_presence_adv_weekend_ogg_end");
// kAdvWeekend: 周末愉快，慢慢来。
inline const std::string_view kClip35 {
    static_cast<const char*>(ogg_presence_adv_weekend_start),
    static_cast<size_t>(ogg_presence_adv_weekend_end - ogg_presence_adv_weekend_start)
};

extern const char ogg_presence_adv_nice_a_start[] asm("_binary_presence_adv_nice_a_ogg_start");
extern const char ogg_presence_adv_nice_a_end[] asm("_binary_presence_adv_nice_a_ogg_end");
// kAdvNiceA: 适合出去走走。
inline const std::string_view kClip36 {
    static_cast<const char*>(ogg_presence_adv_nice_a_start),
    static_cast<size_t>(ogg_presence_adv_nice_a_end - ogg_presence_adv_nice_a_start)
};

extern const char ogg_presence_adv_nice_b_start[] asm("_binary_presence_adv_nice_b_ogg_start");
extern const char ogg_presence_adv_nice_b_end[] asm("_binary_presence_adv_nice_b_ogg_end");
// kAdvNiceB: 祝你今天心情愉快。
inline const std::string_view kClip37 {
    static_cast<const char*>(ogg_presence_adv_nice_b_start),
    static_cast<size_t>(ogg_presence_adv_nice_b_end - ogg_presence_adv_nice_b_start)
};

inline const std::array<std::string_view, 38> kFragmentClips = {{
    kClip0,
    kClip1,
    kClip2,
    kClip3,
    kClip4,
    kClip5,
    kClip6,
    kClip7,
    kClip8,
    kClip9,
    kClip10,
    kClip11,
    kClip12,
    kClip13,
    kClip14,
    kClip15,
    kClip16,
    kClip17,
    kClip18,
    kClip19,
    kClip20,
    kClip21,
    kClip22,
    kClip23,
    kClip24,
    kClip25,
    kClip26,
    kClip27,
    kClip28,
    kClip29,
    kClip30,
    kClip31,
    kClip32,
    kClip33,
    kClip34,
    kClip35,
    kClip36,
    kClip37,
}};

}  // namespace presence
