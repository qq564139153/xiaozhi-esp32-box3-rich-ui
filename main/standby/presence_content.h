#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ui_types.h"

// 有人靠近时说的话：由「当前时间、当前天气、当前位置」拼出来的一句话。
//
// 为什么不再用整句随机：旧版是 20 条互不相关的笑话/知识/假期整句，轮流随机播放，
// 和此刻的时间、天气毫无关系（半夜听到「出太阳的时候…」），体验很怪。
// 现在把一句话拆成若干「片段」，按上下文挑选并按固定语序拼接，例如：
//
//   晚上好，广州现在在下雨，有点凉，出门记得带伞。
//   └问候┘ └位置┘└天气────┘└气温──┘└建议──────┘
//
// 语音来源：运行时合成在这块板上放不下（esp-sr 中文音色库 3.49 MB，app 分区只剩
// 约 1.23 MB），所以每个片段离线合成成一段 ogg，运行时按顺序依次播放；屏幕字幕
// 用同一批片段的文字拼成，因此「看到的」和「听到的」永远是同一句话。
//
// 片段文字只在 presence_content.cc 的 kFragments[] 里定义一次；scripts/gen-presence-clips.py
// 解析该表生成语音与 presence_clips.h。改了文字必须重跑脚本，否则链接期缺符号而失败。
//
// 字幕长度：屏幕气泡最多 3 行、每行约 10 个汉字，所以整句控制在 30 个汉字以内；
// 拼出来超长时会按优先级丢弃可选片段（见 ComposePresenceUtterance）。

// 片段 ID。顺序必须与 presence_content.cc 的 kFragments[] 以及生成的
// presence_clips.h 完全一致；cc 里有编译期检查。
enum class PresenceFragment : uint8_t {
    // ---- 问候（按时段）----
    kGreetMorning,    // 早上好（5–8 点）
    kGreetForenoon,   // 上午好（9–10 点）
    kGreetNoon,       // 中午好（11–12 点）
    kGreetAfternoon,  // 下午好（13–17 点）
    kGreetEvening,    // 晚上好（18–22 点）
    kGreetLateNight,  // 夜深了（23–4 点）
    kGreetHello,      // 你好呀（时间未同步时的兜底）

    // ---- 位置 ----
    // 城市名在构建时取自 CONFIG_RICH_UI_WEATHER_CITY，由生成脚本合成。
    kCity,

    // ---- 天气（按 UiWeatherKind）----
    kWxSunny,
    kWxPartlyCloudy,
    kWxCloudy,
    kWxFog,
    kWxDrizzle,
    kWxRain,
    kWxSnow,
    kWxThunder,

    // ---- 气温档位 ----
    kTempCold,     // < 10 °C
    kTempCool,     // 10–17 °C
    kTempComfort,  // 18–27 °C
    kTempWarm,     // 28–33 °C
    kTempHot,      // >= 34 °C

    // ---- 建议 ----
    kAdvRainA,
    kAdvRainB,
    kAdvMaybeRain,  // 当前没下雨但今天降水概率高
    kAdvSnow,
    kAdvFog,
    kAdvThunder,
    kAdvHotA,
    kAdvHotB,
    kAdvCold,
    kAdvCool,
    kAdvLateNight,
    kAdvMorning,
    kAdvNoon,
    kAdvEvening,
    kAdvWeekend,
    kAdvNiceA,
    kAdvNiceB,

    kCount,
};

// 拼句子所需的上下文。做成纯数据结构而不是让 Compose 自己去读时钟和网络，
// 是为了让「什么情况下说什么」可以脱离设备单独推演和测试。
struct PresenceContext {
    // 时间：time_valid 为 false（SNTP 未同步）时不说问候和时段建议。
    bool time_valid = false;
    int hour = 0;     // 0–23
    int weekday = 0;  // 0 = 周日

    // 天气：weather_valid 为 false（未取到或已过期）时整段天气都不说，
    // 不用「估计」的天气糊弄人。
    bool weather_valid = false;
    UiWeatherKind kind = UiWeatherKind::kUnknown;
    float temperature = 0;
    int precipitation_probability = 0;

    // 位置：只有当前配置的城市名与生成语音时用的一致，才允许说出来
    // （否则字幕写「北京」而喇叭念「广州」）。city 是字幕文字。
    bool city_voice_available = false;
    std::string city;
};

// 拼好的一句话：字幕文字 + 要依次播放的片段。
struct PresenceUtterance {
    std::string text;
    std::vector<PresenceFragment> fragments;
};

// 按上下文拼一句话。random 由调用方提供（esp_random），使本函数是纯函数。
PresenceUtterance ComposePresenceUtterance(const PresenceContext& context, uint32_t random);

// 片段文字，用于日志与字幕。kCity 返回空串（城市名取自上下文）。
const char* PresenceFragmentText(PresenceFragment fragment);
